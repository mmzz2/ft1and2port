@echo off
rem Windows desktop build (MSVC + Ninja). Output: work\build\desktop\
rem Usage: scripts\build-desktop.cmd [Debug^|Release]
rem Needs (docs\BUILD.md): Visual Studio 2022 (or newer) with "Desktop development with C++" (found with vswhere),
rem   CMake 3.22+ and Ninja: Android SDK cmake 4.1.2 or 3.31.6 (ANDROID_HOME, else %LOCALAPPDATA%\Android\Sdk),
rem   else the cmake/ninja that Visual Studio puts on PATH. Override with VCVARS=<vcvars64.bat> / CMAKE_EXE=<cmake.exe>.
setlocal
set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=Release
set "ROOT=%~dp0.."

if defined VCVARS goto have_vc
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_vc
rem Visual Studio 2022 (17.x) first, else the newest with the C++ tools
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -version [17.0^,18.0^) -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
:have_vc
if not exist "%VCVARS%" goto no_vc
call "%VCVARS%" >nul || exit /b 1

if defined CMAKE_EXE goto have_cmake
set "SDK=%ANDROID_HOME%"
if "%SDK%"=="" set "SDK=%ANDROID_SDK_ROOT%"
if "%SDK%"=="" set "SDK=%LOCALAPPDATA%\Android\Sdk"
for %%V in (3.31.6 4.1.2) do if exist "%SDK%\cmake\%%V\bin\cmake.exe" set "CMAKE_EXE=%SDK%\cmake\%%V\bin\cmake.exe"
if not defined CMAKE_EXE set CMAKE_EXE=cmake
:have_cmake
rem ninja.exe sits next to the SDK's cmake.exe
for %%F in ("%CMAKE_EXE%") do if exist "%%~dpFninja.exe" set "PATH=%%~dpF;%PATH%"

"%CMAKE_EXE%" -S "%ROOT%" -B "%ROOT%\work\build\desktop" -G Ninja -DCMAKE_BUILD_TYPE=%CONFIG% || exit /b 1
"%CMAKE_EXE%" --build "%ROOT%\work\build\desktop" || exit /b 1
exit /b 0

:no_vc
echo Visual Studio 2022 C++ tools not found. Install "Desktop development with C++" or set VCVARS. See docs\BUILD.md.
exit /b 1
