@echo off
rem Double-click this file to read the GaitSense SD card.
rem It asks Windows for administrator rights (reading a raw disk needs them), then runs
rem read_sd_card.py in this folder. The CSV is saved in this folder. Nothing is written to the card.
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -ArgumentList '%*' -Verb RunAs"
    exit /b
)
cd /d "%~dp0"
python read_sd_card.py %*
echo.
pause
