@echo off
cd /d "%~dp0"
build_next.exe --walkthrough %*
if errorlevel 1 pause
