@echo off
setlocal
cd /d "%~dp0"

rem Portable package: build jar + exe, collect into dist\, then make a zip.

call build.bat
if errorlevel 1 goto fail

call build-exe.bat
if not exist "PicoPointer.exe" goto fail

if exist dist rmdir /s /q dist
mkdir dist

copy /y "PicoPointer.exe" dist\ >nul
copy /y "PicoPointer-console.exe" dist\ >nul
copy /y "build\ctrl_software.jar" dist\ >nul
copy /y "run-hidden.vbs" dist\ >nul
copy /y "install.bat" dist\ >nul
copy /y "uninstall.bat" dist\ >nul
copy /y "duke.ico" dist\ >nul
copy /y "README.txt" dist\ >nul
copy /y "USB-Driver-README.txt" dist\ >nul

if exist "PicoPointer-portable.zip" del /q "PicoPointer-portable.zip"

powershell -NoProfile -Command "Compress-Archive -Path 'dist\*' -DestinationPath 'PicoPointer-portable.zip' -Force"
if errorlevel 1 goto fail

echo.
echo [OK] dist folder ready
echo [OK] PicoPointer-portable.zip
goto end

:fail
echo [ERROR] package failed
pause

:end
endlocal
