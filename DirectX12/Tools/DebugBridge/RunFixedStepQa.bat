@echo off
setlocal
powershell.exe -NoProfile -File "%~dp0RunFixedStepQa.ps1" %*
exit /b %errorlevel%
