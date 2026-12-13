@echo off
setlocal
cd /d "%~dp0"

rem Build both exes:
rem   PicoPointer.exe          - windowed, no console (daily use)
rem   PicoPointer-console.exe  - console build, shows startup errors

if not exist "build\ctrl_software.jar" call build.bat
if not exist "build\ctrl_software.jar" goto fail

set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
if not exist "%CSC%" goto nocsc

set "ICON="
if exist "duke.ico" set "ICON=/win32icon:duke.ico"

"%CSC%" /nologo /target:winexe /out:"PicoPointer.exe" %ICON% /r:System.Windows.Forms.dll launcher.cs
if errorlevel 1 goto fail

"%CSC%" /nologo /target:exe /out:"PicoPointer-console.exe" %ICON% launcher-console.cs
if errorlevel 1 goto fail

echo.
echo [OK] PicoPointer.exe
echo [OK] PicoPointer-console.exe
goto end

:nocsc
echo [ERROR] csc.exe not found, use run-hidden.vbs instead.
pause
goto end

:fail
echo [ERROR] build failed
pause
goto end

:end
endlocal
