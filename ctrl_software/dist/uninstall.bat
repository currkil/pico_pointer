@echo off
setlocal
rem Remove the installed copy and the desktop shortcut.

set "TARGET=%LOCALAPPDATA%\PicoPointer"

if exist "%TARGET%" (
    rmdir /s /q "%TARGET%"
    echo Removed: %TARGET%
) else (
    echo Not installed: %TARGET%
)

powershell -NoProfile -Command "$p=[Environment]::GetFolderPath('Desktop') + '\PicoPointer.lnk'; if (Test-Path $p) { Remove-Item $p -Force; Write-Host ('Removed shortcut: ' + $p) }"

echo.
echo Done.
pause
endlocal
