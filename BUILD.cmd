@echo off
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build-merged.ps1" %*
if errorlevel 1 (
  echo Build failed. See build-logs and the error above.
  pause
  exit /b 1
)
echo Setup is in artifacts.
pause
