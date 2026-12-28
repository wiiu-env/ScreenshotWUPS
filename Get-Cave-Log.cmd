@echo off
setlocal DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
set "MSYSTEM=MSYS"
set "CHERE_INVOKING=1"
set "CAPTURE_GAME=Cave"
set "WIIU_PROJECT=%CD%"
set "LOG_CURL=%SystemRoot%\System32\curl.exe"
set "DKP_WIFI=C:\devkitPro"
if defined DEVKITPRO if exist "%DEVKITPRO%\msys2\usr\bin\bash.exe" set "DKP_WIFI=%DEVKITPRO%"
if defined WIIU_DKP set "DKP_WIFI=%WIIU_DKP%"
if not exist "%DKP_WIFI%\msys2\usr\bin\bash.exe" (
 echo Cannot find devkitPro MSYS2. Set WIIU_DKP to its Windows installation folder.
 popd
 pause
 exit /b 1
)
"%DKP_WIFI%\msys2\usr\bin\bash.exe" --login -c "exec bash ./get-log.sh"
set "status=%errorlevel%"
if not "%status%"=="0" echo Log retrieval failed. Check the messages above.
popd
pause
exit /b %status%
