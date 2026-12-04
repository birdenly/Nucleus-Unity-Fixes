# Nucleus-Unity-Fixes

**Nucleus-Unity-Fixes** is a standalone native C++ ASI plugin for [Nucleus Co-op](https://github.com/SplitScreen-Me/splitscreenme-nucleus) or standalone use that automatically detects **Unity Mono** and **Unity IL2CPP** games (no BepInEx or MelonLoader required) and applies split-screen fixes via command-line arguments.

If you want to give a thanks: https://ko-fi.com/birden. No perks or help will be given to this, Ko-fi is actually for different non-AI projects I do.

---

## Features

- **Unified Mono & IL2CPP Backend:** Single `NucleusUnityFixes.asi` binary (available in `x64` and `x86`) that automatically detects `GameAssembly.dll` (IL2CPP) or `mono*.dll` (Mono) at runtime.
- **Forced Windowed Mode & Screen Lock:** Applies the requested resolution in windowed mode and hooks Unity's `Screen.SetResolution` / `fullScreenMode` calls so games cannot snap back to fullscreen or fight Nucleus window sizing (combine with `-popupwindow` for borderless).
- **Run In Background:** Keeps unfocused Unity game instances running smoothly.
- **Per-Player Save & PlayerPrefs Isolation:** Redirects `Application.persistentDataPath` and `PlayerPrefs` into isolated `NC_Saves/<player>/prefs.json` folders with file locking and atomic writes.
- **Camera & UI Fixes:** Adjusts camera aspect ratio, FOV, and `CanvasScaler` UI auto-scaling.
- **FPS Limiter & VSync Control:** Disables VSync and sets `Application.targetFrameRate`.
- **Extra DLL Injection:** Optionally loads additional DLLs via `-injectdlls`.
- **Secondary Process Filtering:** Ignores crash reporter executables (`UnityCrashHandler*.exe`, `CrashReport*.exe`).

---

## Installation

1. Download `Nucleus-Unity-Fixes.zip` from the [Releases](../../releases) page.
2. Select the binary matching your game's architecture:
   - 64-bit games: `x64\NucleusUnityFixes.asi`
   - 32-bit games: `x86\NucleusUnityFixes.asi`
3. Place `NucleusUnityFixes.asi` alongside the game's main `.exe`.
4. Install [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader):
   - Place the ASI Loader DLL in the same folder, renamed to a DLL loaded by the game (e.g. `dinput8.dll`, `dsound.dll`, `winmm.dll`).
   - Avoid `winhttp.dll` (BepInEx/Doorstop) or `version.dll` (MelonLoader) if using those mod loaders.

---

## Command-Line Arguments

| Argument | Description |
|---|---|
| `-screen-width <X>` | Sets the target window width (`64`–`32768`, default `1280`). |
| `-screen-height <X>` | Sets the target window height (`64`–`32768`, default `720`). |
| `-nuf-screenlock <0\|1>` | Blocks in-game `Screen.SetResolution` / fullscreen changes after initial setup (default `1`). |
| `-aspect <X.0>` | Sets the 3D camera aspect ratio (`Camera.aspect`). |
| `-fov <X>` | Sets the field of view for the main camera (`Camera.fieldOfView`, `0`–`179`). |
| `-nuf-forceperspective <0\|1>` | Forces `Camera.orthographic = false` before applying `-fov` (default `0`). |
| `-playersave <Name>` | Isolates `Application.persistentDataPath` and `PlayerPrefs` into `NC_Saves/<Name>/`. |
| `-uiautoscale <0\|1>` | Configures `CanvasScaler` components to `ScaleWithScreenSize` + `Expand` (default `0`). |
| `-ui <X>` | Scales the `CanvasScaler` reference resolution (`1920/X`, `1080/X`, default `1`). |
| `-fpslimit <X>` | Disables VSync (`vSyncCount = 0`) and sets `Application.targetFrameRate` (`0`–`1000`). |
| `-injectdlls <A,B,C>` | Loads additional DLLs in order via `LoadLibraryExW`. |

> [!TIP]
> Combine with Unity's built-in `-popupwindow` flag to keep instances borderless without snapping back to a normal windowed border.

---

## Building from Source

Prerequisites:
- Windows with Visual Studio 2019/2022/vNext (with C++ Desktop Development tools installed).

To build both `x64` and `x86` binaries:
```cmd
build.bat
```
Output binaries are generated in `bin\x64\NucleusUnityFixes.asi` and `bin\x86\NucleusUnityFixes.asi`.

You can also build with CMake:
```cmd
cmake -S . -B build -A x64
cmake --build build --config Release
```
