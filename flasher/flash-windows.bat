@echo off
rem Double-click launcher for flash-windows.ps1 (Windows PowerShell is built in).
rem See INSTALLATION.md: Windows needs a one-time WinUSB driver install (Zadig).
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0flash-windows.ps1"
echo.
pause
