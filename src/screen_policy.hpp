#pragma once
#include <cstdint>
namespace nuf {
enum class ScreenAction { None, Apply, Stable, ExternalChange };
// No continuous enforcement against the OS/Nucleus: at most one native resize.
// Game requests are blocked separately by the native Screen API hooks.
struct ScreenPolicy {
    bool initialized=false, confirmed=false, reported=false;
    uint64_t requestedAt=0;
    ScreenAction observe(uint64_t now,int width,int height,bool windowed,int targetWidth,int targetHeight) {
        if(width<=0 || height<=0) return ScreenAction::None; // Minimized/not ready.
        bool matches=width==targetWidth && height==targetHeight && windowed;
        if(!initialized) {
            initialized=true;requestedAt=now;
            if(matches) {confirmed=true;return ScreenAction::Stable;}
            return ScreenAction::Apply;
        }
        if(matches) {
            if(!confirmed) {confirmed=true;return ScreenAction::Stable;}
            return ScreenAction::None;
        }
        if(!reported && now-requestedAt>=2000) {
            reported=true;return ScreenAction::ExternalChange;
        }
        return ScreenAction::None;
    }
};
}
