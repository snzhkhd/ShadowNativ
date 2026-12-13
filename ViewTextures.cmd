@echo off
cd /d "%~dp0"
build\Release\AssetViewer.exe assets %*
if errorlevel 1 pause
