@echo off
setlocal
"%~dp0RaidLens-Setup.exe" -Rollback
set "result=%errorlevel%"
pause
exit /b %result%
