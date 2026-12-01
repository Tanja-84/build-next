@echo off
cd /d "%~dp0"
set ADDR=
set /p ADDR=Host address (for example 192.168.1.10): 
if "%ADDR%"=="" set ADDR=127.0.0.1
build_next.exe --join %ADDR% %*
if errorlevel 1 pause
