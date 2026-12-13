@echo off
setlocal
cd /d "%~dp0"

rem Silent launcher: runs the jar with javaw (no console window stays open).

if not exist "build\ctrl_software.jar" call build.bat
if not exist "build\ctrl_software.jar" (
    echo [ERROR] build failed
    pause
    exit /b 1
)

set "JAVAW=javaw"
if defined JAVA_HOME if exist "%JAVA_HOME%\bin\javaw.exe" set "JAVAW=%JAVA_HOME%\bin\javaw.exe"
where %JAVAW% >nul 2>nul
if errorlevel 1 set "JAVAW=java"

start "" "%JAVAW%" -jar "build\ctrl_software.jar"
endlocal
