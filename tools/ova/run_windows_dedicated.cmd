@echo off
setlocal
cd /d "%~dp0" || exit /b 1
set "provider="
if /i "%~1"=="race" goto race
if not "%~1"=="" goto checkprovider
if not exist "%CD%-private-ql\private-ql-maps.json" goto raceDefault
:checkprovider
if not exist "%CD%-private-ql\private-ql-maps.json" goto ready
set provider=+set sv_ovaAssetPolicy ql +set fs_ovaPrivateQLPath "%CD%-private-ql"
set "startup=+map campgrounds"
:ready
if not "%~1"=="" goto custom
bin\openvamparena.ded.x64.exe +set fs_basepath "." +set fs_basegame baseoa +set fs_game openvamparena +set dedicated 1 +set sv_pure 1 +exec modules/server.cfg %provider% %startup%
exit /b %errorlevel%
:raceDefault
"runtime\python\python.exe" -I -B "runtime\mapgen\src\start_server.py" race --dedicated --port 27960
exit /b %errorlevel%
:race
"runtime\python\python.exe" -I -B "runtime\mapgen\src\start_server.py" --dedicated --port 27960 %*
exit /b %errorlevel%
:custom
bin\openvamparena.ded.x64.exe +set fs_basepath "." +set fs_basegame baseoa +set fs_game openvamparena +set dedicated 1 +set sv_pure 1 +exec modules/server.cfg %provider% %*
exit /b %errorlevel%
