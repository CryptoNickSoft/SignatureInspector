@echo off
setlocal
cd /d "%~dp0"

set "HHC=%ProgramFiles(x86)%\HTML Help Workshop\hhc.exe"
if not exist "%HHC%" set "HHC=C:\PROGRA~2\HTML Help Workshop\hhc.exe"
if not exist "%HHC%" (
    echo hhc.exe not found. Install HTML Help Workshop.
    exit /b 1
)

if exist build rmdir /s /q build
mkdir build
copy /y *.html build\ >nul
copy /y *.css build\ >nul
copy /y *.hhc build\ >nul
copy /y *.hhk build\ >nul
copy /y *.hhp build\ >nul
copy /y logo.png build\ >nul

rem sources are UTF-8, the HTML Help compiler expects windows-1251
powershell -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; Get-ChildItem 'build' -Recurse -File -Include *.html,*.hhc,*.hhk,*.hhp | ForEach-Object { $p=$_.FullName; $t=[IO.File]::ReadAllText($p,[Text.Encoding]::UTF8); [IO.File]::WriteAllText($p,$t,[Text.Encoding]::GetEncoding(1251)) }"
if errorlevel 1 goto :err

cd build
"%HHC%" help.hhp
if not exist SignatureInspector.chm goto :err
cd ..
copy /y build\SignatureInspector.chm ..\SignatureInspector.chm >nul

echo.
echo HELP OK: %~dp0..\SignatureInspector.chm
exit /b 0

:err
echo.
echo HELP BUILD FAILED
exit /b 1
