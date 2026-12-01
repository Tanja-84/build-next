@echo off
cd /d "%~dp0"
rem Network check on one computer: the host here and a bot player in a second window.
start "Build-Next bot" build_next.exe --join 127.0.0.1 --net-bot --size 640x360
build_next.exe --host 2 %*
if errorlevel 1 pause
