@echo off
cd /d "%~dp0"
build\Release\ShadowNative.exe %*
if errorlevel 1 pause
