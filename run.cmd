@echo off
rem Run the Windows build (build\colosseum.exe) with the HD settings run.sh uses.
rem   run.cmd [path\to\GC6E01.iso]   (default: rom\GC6E01.iso or a "Pokemon Colosseum (USA).iso" here)
setlocal
pushd "%~dp0"
if not defined SMS_GX_BACKEND set "SMS_GX_BACKEND=vulkan"
if not defined SMS_GX_SCALE set "SMS_GX_SCALE=4"
if not defined COLO_FPS set "COLO_FPS=60"
if not defined COLO_WIDESCREEN set "COLO_WIDESCREEN=auto"
if not defined SMS_ANISO set "SMS_ANISO=16"
if not defined SMS_TEXTURE_PACK_MB set "SMS_TEXTURE_PACK_MB=3000"
if "%~1"=="" if not defined COLO_DISC if exist "Pokemon Colosseum (USA).iso" set "COLO_DISC=Pokemon Colosseum (USA).iso"
"build\colosseum.exe" %*
set "result=%ERRORLEVEL%"
popd
exit /b %result%
