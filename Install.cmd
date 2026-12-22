@echo off
setlocal
"%~dp0RaidLens-Setup.exe" -Install
set "result=%errorlevel%"
pause
exit /b %result%
