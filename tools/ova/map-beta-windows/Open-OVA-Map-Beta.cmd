@echo off
"%~dp0Open-OVA-Map-Beta.exe" %*
if errorlevel 1 (
    echo(
    pause
    exit /b 1
)
