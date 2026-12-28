@echo off
call "%~dp0Native.cmd" setup
set "result=%errorlevel%"
if not "%result%"=="0" echo Failed. See the first error above and the native log if created.
pause
exit /b %result%
