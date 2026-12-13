@echo off
setlocal
rem Install PicoPointer into %LOCALAPPDATA%\PicoPointer and create a desktop shortcut.
rem Only the runtime files are copied (explicit list), never the whole folder.

set "TARGET=%LOCALAPPDATA%\PicoPointer"
if not exist "%TARGET%" mkdir "%TARGET%"

set "FILES=PicoPointer.exe PicoPointer-console.exe ctrl_software.jar duke.ico README.txt run-hidden.vbs uninstall.bat"

set "COPIED=0"
for %%f in (%FILES%) do (
    if exist "%~dp0%%f" (
        copy /y "%~dp0%%f" "%TARGET%\" >nul
        set /a COPIED+=1
    )
)

if not exist "%TARGET%\PicoPointer.exe" (
    echo [ERROR] PicoPointer.exe not found next to this script.
    pause
    exit /b 1
)

powershell -NoProfile -Command "$ws=New-Object -ComObject WScript.Shell; $lnk=$ws.CreateShortcut([Environment]::GetFolderPath('Desktop') + '\PicoPointer.lnk'); $lnk.TargetPath='%TARGET%\PicoPointer.exe'; $lnk.WorkingDirectory='%TARGET%'; $lnk.IconLocation='%TARGET%\PicoPointer.exe,0'; $lnk.Save()"

echo.
echo Installed to: %TARGET%
echo Desktop shortcut: PicoPointer
echo To remove: run uninstall.bat in that folder.
pause
endlocal
