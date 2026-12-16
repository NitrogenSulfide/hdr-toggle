@echo off
setlocal
cd /d "%~dp0"
if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto build
set "finder=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%finder%" goto missing
for /f "usebackq tokens=*" %%i in (`"%finder%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vsroot=%%i"
if not defined vsroot goto missing
call "%vsroot%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
:build
if not exist bin mkdir bin
rc /nologo /fo bin\version.res version.rc || exit /b 1
cl /nologo /W4 /std:c++17 /O1 /MT /EHsc /DUNICODE /D_UNICODE main.cpp bin\version.res /Fobin\ /Febin\HdrToggle.exe user32.lib shell32.lib /link /SUBSYSTEM:WINDOWS
exit /b %errorlevel%
:missing
echo Install the MSVC x64 C++ build tools and Windows SDK.
exit /b 1
