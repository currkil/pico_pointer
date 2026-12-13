@echo off
setlocal
cd /d "%~dp0"

rem Build a Windows installer (self-extracting EXE) using IExpress.
rem Output: PicoPointer-Setup.exe

call package.bat
if not exist "dist\PicoPointer.exe" goto fail

powershell -NoProfile -ExecutionPolicy Bypass -File "tools\make-setup.ps1"
if errorlevel 1 goto fail

if not exist "PicoPointer-Setup.exe" goto fail

echo.
echo [OK] PicoPointer-Setup.exe
goto end

:fail
echo [ERROR] installer build failed
pause

:end
endlocal
