@echo off
cd /d "%~dp0"
build_next.exe --renderer truecolor --gpu-scale 6 --fps %*
if errorlevel 1 pause
