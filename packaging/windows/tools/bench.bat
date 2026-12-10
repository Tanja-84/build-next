@echo off
cd /d "%~dp0.."
echo Benchmark: SW8, GPU 256 colors and true color on all maps (ms per frame). The window closes by itself.
build_next.exe --gpu-bench %*
echo.
echo The same with true color 2556x1440 (x6):
build_next.exe --gpu-bench --gpu-scale 6 %*
pause
