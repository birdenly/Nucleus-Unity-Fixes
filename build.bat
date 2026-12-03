@echo off
setlocal
rem Builds NucleusUnityFixes.asi for x64 and x86 (bin\x64, bin\x86).

set "ROOT=%~dp0"
set "VCVARS="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" (
    echo vcvarsall.bat not found
    exit /b 1
)

call :build x64 || exit /b 1
call :build x86 || exit /b 1
echo.
echo Done: bin\x64\NucleusUnityFixes.asi  bin\x86\NucleusUnityFixes.asi
exit /b 0

:build
setlocal
set "ARCH=%~1"
set "OUT=%ROOT%bin\%ARCH%"
set "OBJ=%ROOT%obj\%ARCH%"
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OBJ%" mkdir "%OBJ%"
call "%VCVARS%" %ARCH% >nul || exit /b 1

set "TP=%ROOT%third_party"
if "%ARCH%"=="x64" (set "HDE=%TP%\src\hde\hde64.c") else (set "HDE=%TP%\src\hde\hde32.c")

echo === Building %ARCH% ===
cl /nologo /LD /O2 /MT /EHsc /std:c++17 /utf-8 /W4 /DNDEBUG ^
   /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE ^
   /I"%ROOT%src" /I"%TP%" /I"%TP%\include" /Fo"%OBJ%\\" ^
   "%ROOT%src\core.cpp" ^
   "%ROOT%src\platform.cpp" ^
   "%ROOT%src\runtime.cpp" ^
   "%ROOT%src\screen_hooks.cpp" ^
   "%ROOT%src\prefs.cpp" ^
   "%ROOT%src\visual.cpp" ^
   "%ROOT%src\main.cpp" ^
   "%TP%\src\hook.c" "%TP%\src\buffer.c" "%TP%\src\trampoline.c" "%HDE%" ^
   /Fe"%OUT%\NucleusUnityFixes.asi" ^
   /link /DLL shell32.lib user32.lib || exit /b 1
endlocal
exit /b 0
