@echo off
cd /d "%~dp0"
build_next.exe --mod mods\strider %*
if errorlevel 1 pause
