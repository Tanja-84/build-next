@echo off
cd /d "%~dp0"
build_next.exe %*
if errorlevel 1 pause
