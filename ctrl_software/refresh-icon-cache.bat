@echo off
setlocal
rem Force Windows Explorer to rebuild its icon cache (run after replacing an exe icon).

echo Stopping Explorer...
taskkill /f /im explorer.exe >nul 2>nul
timeout /t 2 /nobreak >nul

echo Clearing icon cache...
del /a /f /q "%LOCALAPPDATA%\IconCache.db" >nul 2>nul
del /a /f /q "%LOCALAPPDATA%\Microsoft\Windows\Explorer\iconcache_*.db" >nul 2>nul
del /a /f /q "%LOCALAPPDATA%\Microsoft\Windows\Explorer\thumbcache_*.db" >nul 2>nul

echo Starting Explorer...
start explorer.exe
ie4uinit.exe -show >nul 2>nul

echo.
echo Done. Icon cache cleared.
pause
endlocal
