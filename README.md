# Nucleus-Unity-Fixes

Nucleus-Unity-Fixes is an ASI plugin for [Nucleus Co-op](https://github.com/SplitScreen-Me/splitscreenme-nucleus) or standalone use that adds common split-screen and window fixes to Unity games via command-line arguments.

It automatically detects both **Unity Mono** and **Unity IL2CPP** games without needing BepInEx or MelonLoader.

If you want to give a thanks: https://ko-fi.com/birden. No perks or help will be given to this, Ko-fi is actually for different non-AI projects I do.

---

## What It Does

- **Works on Mono & IL2CPP:** Automatically detects which Unity runtime the game uses — one `.asi` works for both.
- **Windowed Mode & Screen Lock:** Starts the game at your chosen resolution in windowed mode and stops it from snapping back to fullscreen or fighting Nucleus window sizing.
- **Run in Background:** Keeps Unity games running smoothly even when their window is not in focus.
- **Per-Player Saves:** Separates each player's game saves and settings into `NC_Saves\<player>\` so instances do not overwrite each other.
- **Camera & UI Adjustments:** Lets you fix stretched cameras (aspect ratio and FOV) and scale the in-game UI for split-screen.
- **FPS Cap & Extra DLLs:** Disables VSync, caps frame rate, and can load extra DLLs at launch if needed.

---

## How to Use

1. Download `Nucleus-Unity-Fixes.zip` from the [Releases](../../releases) page.
2. Pick the `.asi` file that matches your game:
   - 64-bit games: `x64\NucleusUnityFixes.asi`
   - 32-bit games: `x86\NucleusUnityFixes.asi`
3. Copy `NucleusUnityFixes.asi` into the game's folder (next to the `.exe`).
4. Install [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) in the same folder, renamed to a DLL the game loads (for example `dinput8.dll`, `dsound.dll`, or `winmm.dll`).
   - If you also use BepInEx or MelonLoader, avoid `winhttp.dll` (BepInEx) and `version.dll` (MelonLoader).
5. Pass the arguments you want when launching the game.

---

## Command-Line Arguments

| Argument | What it does |
|---|---|
| `-screen-width <X>` | Sets the window width (`64`–`32768`, default `1280`). |
| `-screen-height <X>` | Sets the window height (`64`–`32768`, default `720`). |
| `-screenlock <0\|1>` | Prevents the game from changing resolution or switching back to fullscreen after startup (default `1`). |
| `-aspect <X.0>` | Forces the 3D camera aspect ratio (for example `1.777` for 16:9). |
| `-fov <X>` | Sets the camera field of view (`0`–`179`). |
| `-forceperspective <0\|1>` | Switches orthographic cameras to perspective mode before applying `-fov` (default `0`). |
| `-playersave <Name>` | Separates this player's saves and preferences into `NC_Saves/<Name>/`. |
| `-uiautoscale <0\|1>` | Automatically adjusts Unity UI canvases so menus fit split-screen windows (default `0`). |
| `-ui <X>` | Scales the UI size (default `1`; higher values make UI elements larger/smaller depending on the game). |
| `-fpslimit <X>` | Turns off VSync and caps the game's FPS (`0`–`1000`). |
| `-injectdlls <A,B,C>` | Loads extra DLLs at startup, separated by commas. |

> [!TIP]
> Add Unity's built-in `-popupwindow` argument alongside `-screen-width` / `-screen-height` to run borderless without the game restoring window borders.

---

## Building from Source

Requires Windows and Visual Studio 2019/2022 with C++ Desktop Development tools.

```cmd
build.bat
```

Outputs `bin\x64\NucleusUnityFixes.asi` and `bin\x86\NucleusUnityFixes.asi`.

You can also build with CMake:
```cmd
cmake -S . -B build -A x64
cmake --build build --config Release
```

---

## License

Licensed under the [GNU General Public License v3.0](LICENSE). Third-party libraries under `third_party/` keep their original licenses.
