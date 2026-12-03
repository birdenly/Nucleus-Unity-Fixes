#include "features.hpp"
#include "screen_policy.hpp"
#include "screen_hooks.hpp"
#include <algorithm>

namespace nuf {
namespace {

struct Visual {
    const Method *width = nullptr, *height = nullptr, *mode = nullptr, *full = nullptr, *resolution = nullptr;
    const Method *background = nullptr, *vsync = nullptr, *fps = nullptr;
    const Method *camera = nullptr, *aspect = nullptr, *fov = nullptr, *orthographic = nullptr;
    const Method *find = nullptr, *uiMode = nullptr, *uiReference = nullptr, *uiMatch = nullptr;
    Class* scaler = nullptr;
    Field *uiModeField = nullptr, *uiMatchField = nullptr;
    int resolutionKind = 0; // 3 enum; 4 enum/int; 5 enum/RefreshRate; 6 bool/3; 7 bool/4
    bool screenOn = false, backgroundOn = false, fpsOn = false, cameraOn = false, uiOn = false, findSorted = false;
    ULONGLONG lastScreen = 0, lastUi = 0;
} v;

ScreenPolicy screenPolicy;

void missing(const std::string& feature) { status.fetch_or(VisualPartial); log("UNAVAILABLE: " + feature); }
void failed(const std::string& feature, const std::exception& ex) { status.fetch_or(VisualPartial); error(feature + " disabled after failure: " + ex.what()); }
void one(const Method* m, void* o, void* arg) { void* args[] = {arg}; api.call(m, o, args); }

void screen() {
    auto now = GetTickCount64();
    if (now - v.lastScreen < 250) return;
    v.lastScreen = now;
    int w = unbox<int>(api.call(v.width)), h = unbox<int>(api.call(v.height));
    bool full = v.full ? unbox<bool>(api.call(v.full)) : false;
    int mode = v.mode ? unbox<int>(api.call(v.mode)) : 3;
    auto action = screenPolicy.observe(now, w, h, !full && mode == 3, config.width, config.height);
    if (action == ScreenAction::Stable) { log("SCREEN_STABLE: target window size observed"); armScreenHooks(); }
    if (action == ScreenAction::ExternalChange) {
        status.fetch_or(VisualPartial);
        log("SCREEN_EXTERNAL_SIZE: current=" + std::to_string(w) + "x" + std::to_string(h) +
            " target=" + std::to_string(config.width) + "x" + std::to_string(config.height) +
            "; not repeating SetResolution to avoid fighting Nucleus/OS.");
    }
    if (action != ScreenAction::Apply) return;
    log("SCREEN_APPLY_ONCE: " + std::to_string(config.width) + "x" + std::to_string(config.height) + " Windowed");
    int windowed = 3, refresh = 0;
    bool off = false;
    struct Refresh { uint32_t numerator, denominator; } rate{0, 1};
    void* args[] = {&config.width, &config.height, &windowed, nullptr};
    if (v.resolutionKind == 4) args[3] = &refresh;
    else if (v.resolutionKind == 5) args[3] = &rate;
    else if (v.resolutionKind == 6 || v.resolutionKind == 7) { args[2] = &off; args[3] = &refresh; }
    ScreenWriteScope allowInitial;
    api.call(v.resolution, nullptr, args);
    armScreenHooks();
}

void camera() {
    static bool aspectLogged = false, fovLogged = false;
    auto object = api.call(v.camera);
    if (!object) return;
    Root cam(object);
    if (!cam.get()) return;
    if (config.aspect > 0 && v.aspect) {
        one(v.aspect, cam.get(), &config.aspect);
        if (!aspectLogged) { aspectLogged = true; log("CAMERA_ASPECT_APPLIED: " + std::to_string(config.aspect)); }
    }
    if (config.fov > 0 && v.fov) {
        if (config.forcePerspective && v.orthographic) { bool off = false; one(v.orthographic, cam.get(), &off); }
        one(v.fov, cam.get(), &config.fov);
        if (!fovLogged) { fovLogged = true; log("CAMERA_FOV_APPLIED: " + std::to_string(config.fov)); }
    }
}

void ui() {
    auto now = GetTickCount64();
    if (now - v.lastUi < 2000) return;
    v.lastUi = now;
    Root type(api.type_get_object(api.class_get_type(v.scaler)));
    int sortMode = 0;
    void* args[] = {type.get(), &sortMode};
    Root array(api.call(v.find, nullptr, args));
    if (!array.get()) return;
    uintptr_t count = api.array_length(array.get());
    if (count > 100000) throw std::runtime_error("Unexpected CanvasScaler array size");
    const Method* getValue = nullptr;
    for (auto c = api.object_get_class(array.get()); c && !getValue; c = api.class_get_parent(c))
        getValue = api.method(c, "GetValue", {"System.Int32"}, "System.Object", false);
    if (!getValue) throw std::runtime_error("Array.GetValue(Int32) metadata stripped");
    for (int i = 0; i < int(count); ++i) {
        void* index[] = {&i};
        Root scaler(api.call(getValue, array.get(), index));
        if (!scaler.get()) continue;
        int mode = 1, match = 1; // ScaleWithScreenSize and Expand.
        struct Vector2 { float x, y; } ref{1920.f / config.uiScale, 1080.f / config.uiScale};
        if (v.uiMode) one(v.uiMode, scaler.get(), &mode);
        else api.field_set_value(scaler.get(), v.uiModeField, &mode);
        one(v.uiReference, scaler.get(), &ref);
        if (v.uiMatch) one(v.uiMatch, scaler.get(), &match);
        else api.field_set_value(scaler.get(), v.uiMatchField, &match);
    }
}

} // namespace

void discoverVisuals() {
    auto s = api.klass("UnityEngine", "Screen"), a = api.klass("UnityEngine", "Application");
    auto q = api.klass("UnityEngine", "QualitySettings"), c = api.klass("UnityEngine", "Camera");
    v.width = api.method(s, "get_width", {}, "System.Int32", true);
    v.height = api.method(s, "get_height", {}, "System.Int32", true);
    v.mode = api.method(s, "get_fullScreenMode", {}, "UnityEngine.FullScreenMode", true);
    v.full = api.method(s, "get_fullScreen", {}, "System.Boolean", true);
    v.resolution = api.method(s, "SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode"}, "System.Void", true);
    v.resolutionKind = 3;
    if (!v.resolution) { v.resolution = api.method(s, "SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "System.Int32"}, "System.Void", true); v.resolutionKind = 4; }
    if (!v.resolution) { v.resolution = api.method(s, "SetResolution", {"System.Int32", "System.Int32", "UnityEngine.FullScreenMode", "UnityEngine.RefreshRate"}, "System.Void", true); v.resolutionKind = 5; }
    if (!v.resolution) { v.resolution = api.method(s, "SetResolution", {"System.Int32", "System.Int32", "System.Boolean"}, "System.Void", true); v.resolutionKind = 6; }
    if (!v.resolution) { v.resolution = api.method(s, "SetResolution", {"System.Int32", "System.Int32", "System.Boolean", "System.Int32"}, "System.Void", true); v.resolutionKind = 7; }
    v.screenOn = v.width && v.height && (v.mode || v.full) && v.resolution;
    if (!v.screenOn) missing("Screen windowed resolution");
    if (v.screenOn) installScreenHooks(s);

    v.background = api.method(a, "set_runInBackground", {"System.Boolean"}, "System.Void", true);
    v.backgroundOn = v.background != nullptr;
    if (!v.backgroundOn) {
        auto getter = api.method(a, "get_runInBackground", {}, "System.Boolean", true);
        if (getter) log(std::string("BACKGROUND_STATE: ") + (unbox<bool>(api.call(getter)) ? "enabled" : "disabled") + "; setter absent from build");
        missing("Application.set_runInBackground is absent; cannot enforce background execution");
    }

    if (config.fps > 0) {
        v.vsync = api.method(q, "set_vSyncCount", {"System.Int32"}, "System.Void", true);
        v.fps = api.method(a, "set_targetFrameRate", {"System.Int32"}, "System.Void", true);
        v.fpsOn = v.vsync && v.fps;
        if (!v.fpsOn) missing("FPS/VSync");
    }

    if (config.aspect > 0 || config.fov > 0) {
        v.camera = api.method(c, "get_main", {}, "UnityEngine.Camera", true);
        v.aspect = api.method(c, "set_aspect", {"System.Single"}, "System.Void", false);
        v.fov = api.method(c, "set_fieldOfView", {"System.Single"}, "System.Void", false);
        v.orthographic = api.method(c, "set_orthographic", {"System.Boolean"}, "System.Void", false);
        v.cameraOn = v.camera && ((config.aspect > 0 && v.aspect) || (config.fov > 0 && v.fov));
        if (!v.camera || (config.aspect > 0 && !v.aspect) || (config.fov > 0 && !v.fov) || (config.forcePerspective && !v.orthographic))
            missing("One or more requested camera methods");
    }

    if (config.uiAuto) {
        v.scaler = api.klass("UnityEngine.UI", "CanvasScaler");
        auto o = api.klass("UnityEngine", "Object");
        v.find = api.method(o, "FindObjectsOfType", {"System.Type"}, "UnityEngine.Object[]", true);
        if (!v.find) {
            v.find = api.method(o, "FindObjectsByType", {"System.Type", "UnityEngine.FindObjectsSortMode"}, "UnityEngine.Object[]", true);
            v.findSorted = true;
        }
        v.uiMode = api.method(v.scaler, "set_uiScaleMode", {"UnityEngine.UI.CanvasScaler+ScaleMode"}, "System.Void", false);
        v.uiReference = api.method(v.scaler, "set_referenceResolution", {"UnityEngine.Vector2"}, "System.Void", false);
        v.uiMatch = api.method(v.scaler, "set_screenMatchMode", {"UnityEngine.UI.CanvasScaler+ScreenMatchMode"}, "System.Void", false);
        if (!v.uiMode) v.uiModeField = api.field(v.scaler, "m_UiScaleMode", "UnityEngine.UI.CanvasScaler+ScaleMode");
        if (!v.uiMatch) v.uiMatchField = api.field(v.scaler, "m_ScreenMatchMode", "UnityEngine.UI.CanvasScaler+ScreenMatchMode");
        if (v.uiModeField || v.uiMatchField) log("UI_FIELD_FALLBACK: using typed CanvasScaler fields for missing setters");
        v.uiOn = v.find && (v.uiMode || v.uiModeField) && v.uiReference && (v.uiMatch || v.uiMatchField);
        if (!v.scaler) missing("UI: UnityEngine.UI.CanvasScaler class is not loaded");
        if (!v.find) missing("UI: Object.FindObjectsOfType/FindObjectsByType signature");
        if (v.scaler && !v.uiMode && !v.uiModeField) missing("UI: CanvasScaler.set_uiScaleMode signature");
        if (v.scaler && !v.uiReference) missing("UI: CanvasScaler.set_referenceResolution signature");
        if (v.scaler && !v.uiMatch && !v.uiMatchField) missing("UI: CanvasScaler.set_screenMatchMode signature");
    }
    log("VISUAL_METHODS: screen=" + std::to_string(v.screenOn) + " background=" + std::to_string(v.backgroundOn) +
        " fps=" + std::to_string(v.fpsOn) + " camera=" + std::to_string(v.cameraOn) + " ui=" + std::to_string(v.uiOn));
}

void visualTick() {
    prefsTick();
    if (!(status.fetch_or(FirstTick) & FirstTick))
        log("FIRST_TICK: executing visual adjustments on Unity main thread");
    if (v.backgroundOn) try { bool on = true; one(v.background, nullptr, &on); } catch (const std::exception& e) { v.backgroundOn = false; failed("Background", e); }
    if (v.screenOn) try { screen(); } catch (const std::exception& e) { v.screenOn = false; failed("Screen", e); }
    if (v.fpsOn) try { int zero = 0; one(v.vsync, nullptr, &zero); one(v.fps, nullptr, &config.fps); } catch (const std::exception& e) { v.fpsOn = false; failed("FPS", e); }
    if (v.cameraOn) try { camera(); } catch (const std::exception& e) { v.cameraOn = false; failed("Camera", e); }
    if (v.uiOn) try { ui(); } catch (const std::exception& e) { v.uiOn = false; failed("UI", e); }
}

}
