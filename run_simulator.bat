@echo off
setlocal
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
cd /d "%~dp0"
if not exist "%~dp0.local\card" mkdir "%~dp0.local\card"
build\host\meta_page.exe --card "%~dp0.local\card" %*
