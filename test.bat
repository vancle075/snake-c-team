@echo off
setlocal
cd /d "%~dp0"
if exist D:\msys64\ucrt64\bin\gcc.exe set "PATH=D:\msys64\ucrt64\bin;%PATH%"
gcc -std=c11 -Wall -Wextra -O2 game.c ai.c test.c -o tests.exe
if errorlevel 1 goto fail
tests.exe > results.txt
if errorlevel 1 goto fail
type results.txt
if "%1"=="" pause
exit /b 0
:fail
echo Test failed. Check GCC and map files.
if "%1"=="" pause
exit /b 1
