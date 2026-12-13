@echo off
setlocal
cd /d "%~dp0"

rem Debug launcher: shows the log panel and the diagnose button.

if not exist "build\classes\com\pico\pointer\App.class" call build.bat

java -cp "build\classes" com.pico.pointer.App --debug
echo.
echo (exit code %ERRORLEVEL%)
pause
endlocal
