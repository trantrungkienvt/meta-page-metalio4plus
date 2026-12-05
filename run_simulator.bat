@echo off
setlocal
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
cd /d "%~dp0"
build\host\meta_page.exe --card "%~dp0.local\card" %*
