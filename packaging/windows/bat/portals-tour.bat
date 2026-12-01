@echo off
cd /d "%~dp0"
build_next.exe --testmap portals --walkthrough --takeover %*
if errorlevel 1 pause
