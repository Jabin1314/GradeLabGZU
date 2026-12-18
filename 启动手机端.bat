@echo off
setlocal
cd /d "%~dp0"
if not exist GradeLab-MobileCore.exe (
    call build_gui.bat
    if errorlevel 1 goto failed
)
python -X utf8 mobile_server.py %*
if errorlevel 1 goto failed
exit /b 0

:failed
pause
exit /b 1
