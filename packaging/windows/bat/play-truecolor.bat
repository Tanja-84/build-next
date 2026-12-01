@echo off
cd /d "%~dp0"
build_next.exe --renderer truecolor %*
if errorlevel 1 pause
