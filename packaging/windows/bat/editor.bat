@echo off
cd /d "%~dp0"
build_next.exe --edit %*
if errorlevel 1 pause
