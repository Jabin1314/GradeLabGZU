@echo off
setlocal
cd /d "%~dp0"
set "flags=-std=c99 -O2 -Wall -Wextra -Werror -D_WIN32_WINNT=0x0601"
gcc %flags% main.c -o gradelab.exe -lshell32
if errorlevel 1 exit /b 1
gcc %flags% -Dmain=gradelab_console_main -c main.c -o gradelab_core.o
if errorlevel 1 exit /b 1
windres grade_ui.rc -O coff -o grade_ui.o
if errorlevel 1 exit /b 1
gcc %flags% -municode -mwindows gui.c gradelab_core.o grade_ui.o -lcomctl32 -lshell32 -o GradeLab-GUI.exe
if errorlevel 1 exit /b 1
gcc %flags% -municode mobile_core.c gradelab_core.o -lshell32 -o GradeLab-MobileCore.exe
exit /b %errorlevel%
