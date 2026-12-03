@echo off
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :novs

for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto :novs

call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 goto :err

rc /nologo /fo app_x86.res app.rc
if errorlevel 1 goto :err

cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /W3 /DUNICODE /D_UNICODE ^
   main.cpp app_x86.res ^
   /link /SUBSYSTEM:WINDOWS /OUT:SignatureInspector.exe ^
   user32.lib gdi32.lib gdiplus.lib shell32.lib comdlg32.lib comctl32.lib ole32.lib shlwapi.lib dwmapi.lib uxtheme.lib advapi32.lib
if errorlevel 1 goto :err

echo.
echo BUILD OK: %~dp0SignatureInspector.exe
exit /b 0

:novs
echo Visual Studio Build Tools with C++ workload not found.
exit /b 1

:err
echo.
echo BUILD FAILED
exit /b 1
