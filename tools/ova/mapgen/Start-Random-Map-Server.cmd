@echo off
setlocal
set "OVA_PATH=%~dp0"
if not exist "%OVA_PATH%tools\ova\python\python.exe" set "OVA_PATH=%~dp0..\..\..\"
cd /d "%OVA_PATH%"
"%OVA_PATH%tools\ova\python\python.exe" -I -B "%OVA_PATH%tools\ova\mapgen\src\start_server.py" race
if errorlevel 1 pause
