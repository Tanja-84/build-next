@echo off
cd /d "%~dp0"
build_next.exe --net-local 4 %*
if errorlevel 1 pause
