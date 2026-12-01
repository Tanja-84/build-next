@echo off
cd /d "%~dp0"
set N=
set /p N=How many players (2-8, Enter = 2): 
if "%N%"=="" set N=2
echo.
echo This computer hosts the game on UDP port 27660.
echo The other players run join-game.bat and type one of these addresses:
ipconfig | findstr /c:"IPv4"
echo Browsers on the same network: open http://ADDRESS:27660/ (phone, tablet, another computer).
echo.
build_next.exe --host %N% %*
if errorlevel 1 pause
