@echo off
setlocal
cd /d "%~dp0"
if exist D:\msys64\ucrt64\bin\gcc.exe set "PATH=D:\msys64\ucrt64\bin;%PATH%"
gcc -std=c11 -Wall -Wextra -O2 -static -mwindows main.c game.c ai.c net.c -o Snake.exe -lgdi32 -lwinmm -lws2_32 -liphlpapi
if errorlevel 1 (
    echo Build failed. Close Snake.exe and check MinGW GCC.
    pause
    exit /b 1
)
echo Built Snake.exe
