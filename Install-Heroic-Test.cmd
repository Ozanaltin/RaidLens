@echo off
setlocal
"%~dp0RaidLens-Setup.exe" -HeroicTest
set "result=%errorlevel%"
pause
exit /b %result%
