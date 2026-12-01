@echo off
cd /d "%~dp0"
build_next.exe --testmap voxels --cam 2048,2350,-7000,1536,-30 --orbit %*
if errorlevel 1 pause
