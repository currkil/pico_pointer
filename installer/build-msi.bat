@echo off
setlocal
cd /d "%~dp0"

rem Build PicoPointer.msi + PicoPointer-Setup.exe (bundle with Temurin JRE 17).
rem Requires: wix\tools (WiX 3.14) and temurin-jre17-x64.msi in this folder.

set "WIX=%~dp0wix\tools"
if not exist "%WIX%\candle.exe" (
    echo [ERROR] WiX toolset missing: %WIX%
    pause
    exit /b 1
)

set "TMP=%~dp0tmp"
set "TEMP=%~dp0tmp"
if not exist "%TMP%" mkdir "%TMP%"

rem 1. refresh dist\ (jar + exe + readme ...)
call ..\ctrl_software\package.bat
if errorlevel 1 goto fail
call ..\ctrl_software\build-exe.bat
if errorlevel 1 goto fail
if not exist "..\ctrl_software\dist\PicoPointer.exe" goto fail

rem 2. MSI (Chinese UI via zh-CN.wxl)
"%WIX%\candle.exe" -nologo -ext WixUIExtension PicoPointer.wxs
if errorlevel 1 goto fail
"%WIX%\light.exe" -nologo -sval -cultures:zh-CN -loc zh-CN.wxl -ext WixUIExtension -ext WixUtilExtension -o PicoPointer.msi PicoPointer.wixobj
if errorlevel 1 goto fail
echo [OK] PicoPointer.msi

rem 3. bundle
if not exist "temurin-jre17-x64.msi" (
    echo [WARN] temurin-jre17-x64.msi not found, skipping bundle
    goto done
)
"%WIX%\candle.exe" -nologo -ext WixBalExtension -ext WixUtilExtension Bundle.wxs
if errorlevel 1 goto fail
"%WIX%\light.exe" -nologo -sval -cultures:zh-CN -loc zh-CN.wxl -ext WixBalExtension -ext WixUtilExtension -o PicoPointer-Setup.exe Bundle.wixobj
if errorlevel 1 goto fail
echo [OK] PicoPointer-Setup.exe

:done
echo.
echo Build finished.
goto end

:fail
echo [ERROR] build failed
pause

:end
endlocal
