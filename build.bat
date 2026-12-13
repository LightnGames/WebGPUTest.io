@echo off
setlocal
rem EMSDK is the emsdk folder. Default: ..\emsdk
if not defined EMSDK set "EMSDK=%~dp0..\emsdk"
call "%EMSDK%\emsdk_env.bat" >nul 2>&1
cd /d "%~dp0"
if not exist build mkdir build
call em++ src/main.cpp -o build/main.js -std=c++26 -O2 -Wall --use-port=emdawnwebgpu --embed-file assets
exit /b %ERRORLEVEL%
