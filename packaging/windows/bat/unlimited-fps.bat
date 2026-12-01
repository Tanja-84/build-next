@echo off
cd /d "%~dp0"
build_next.exe --no-vsync --fps %*
if errorlevel 1 pause
