@echo off
setlocal
set "WIIU_PROJECT=%~dp0."
set "MSYSTEM=MSYS"
set "CHERE_INVOKING=1"
set "BASH_EXE="
if defined DEVKITPRO if exist "%DEVKITPRO%\msys2\usr\bin\bash.exe" set "BASH_EXE=%DEVKITPRO%\msys2\usr\bin\bash.exe"
if not defined BASH_EXE if exist "C:\devkitPro\msys2\usr\bin\bash.exe" set "BASH_EXE=C:\devkitPro\msys2\usr\bin\bash.exe"
if defined WIIU_DKP set "BASH_EXE=%WIIU_DKP%\msys2\usr\bin\bash.exe"
if not exist "%BASH_EXE%" (
 echo Could not locate devkitPro MSYS2. See NATIVE-WINDOWS.md.
 echo For a custom installation set WIIU_DKP to its Windows directory.
 exit /b 1
)
set "WIIU_MODE=build"
if /i "%~1"=="setup" set "WIIU_MODE=setup"
pushd "%~dp0" || exit /b 1
"%BASH_EXE%" --login -c "exec bash ./native.sh $WIIU_MODE"
set "result=%errorlevel%"
popd
exit /b %result%
