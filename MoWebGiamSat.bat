@echo off
title AirGuard STM32-ESP32 Monitor (localhost:8080)
cd /d "%~dp0"
echo Dang khoi dong may chu web tai http://localhost:8080 ...
start "" "http://localhost:8080"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0server.ps1" -Port 8080
pause
