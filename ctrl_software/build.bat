@echo off
setlocal
cd /d "%~dp0"

rem ---- compile (output: build\classes) then run smoke tests ----
where javac >nul 2>nul
if errorlevel 1 (
    echo [ERROR] javac not found in PATH.
    echo         Install JDK 17 and add its bin directory to PATH.
    pause
    exit /b 1
)

if exist build\classes rmdir /s /q build\classes
mkdir build\classes

dir /s /b src\main\java\*.java > build\sources.txt
if errorlevel 1 (
    echo [ERROR] cannot list java sources
    pause
    exit /b 1
)

javac -encoding UTF-8 -d build\classes @build\sources.txt
if errorlevel 1 (
    echo.
    echo [ERROR] compile failed
    pause
    exit /b 1
)

echo.
echo [OK] compiled to build\classes
echo.
echo ---- smoke test ----
java -Dfile.encoding=UTF-8 -cp build\classes com.pico.pointer.SelfTest
if errorlevel 1 (
    echo [ERROR] smoke test failed
    pause
    exit /b 1
)

echo.
echo ---- package jar ----
jar --create --file build\ctrl_software.jar --main-class com.pico.pointer.App -C build\classes .
if errorlevel 1 (
    echo [ERROR] jar failed
    pause
    exit /b 1
)
echo [OK] build\ctrl_software.jar
endlocal
