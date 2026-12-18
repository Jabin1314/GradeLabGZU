@echo off
setlocal
cd /d "%~dp0"
if not exist GradeLab-GUI.exe (
    call build_gui.bat
    if errorlevel 1 goto failed
)
start "" GradeLab-GUI.exe
exit /b 0

:failed
pause
exit /b 1
