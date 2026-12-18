@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
if not exist gradelab.exe (
    gcc -std=c99 -O2 -Wall -Wextra -D_WIN32_WINNT=0x0601 main.c -o gradelab.exe -lshell32
    if errorlevel 1 goto failed
)
if not exist guangzhou_demo.csv (
    copy guangzhou_sample.csv guangzhou_demo.csv >nul
    if errorlevel 1 goto failed
)
echo [Demo] Simulated data: guangzhou_demo.csv
gradelab.exe guangzhou_demo.csv
if errorlevel 1 goto failed
exit /b 0

:failed
pause
exit /b 1
