@echo off
setlocal
echo Open http://127.0.0.1:8088 on this computer after the server starts.
echo This demo never connects to a real openASC box.
call "%~dp0Run-Controller.cmd" --demo
pause
