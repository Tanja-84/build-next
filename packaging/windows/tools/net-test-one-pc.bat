@echo off
cd /d "%~dp0.."
rem Network check on one computer: the host here and a bot player in a second window.
rem (A game with real players: build_next.exe - Games - Network game: host or join.)
start "Build-Next bot" build_next.exe --join 127.0.0.1 --net-bot --size 640x360
build_next.exe --host 2 %*
if errorlevel 1 pause
