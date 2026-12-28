@echo off
setlocal
cd /d "%~dp0"
docker info >nul 2>&1
if errorlevel 1 (
  echo Start Docker Desktop in Linux containers mode, then run Build.cmd again.
  exit /b 1
)
docker build -t screenshot-discord-wups . || exit /b 1
docker run --rm -v "%cd%:/project" -w /project screenshot-discord-wups make clean || exit /b 1
docker run --rm -v "%cd%:/project" -w /project screenshot-discord-wups make -j2 || exit /b 1
if not exist screenshot.wps exit /b 1
echo Built "%cd%\screenshot.wps"
