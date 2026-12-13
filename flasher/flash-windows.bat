@echo off
rem Wait for a CH552 in programming (bootloader) mode, then flash it. Windows.
rem See INSTALLATION.md: Windows needs a one-time WinUSB driver install (Zadig).
setlocal
cd /d "%~dp0"
set "WCHISP=wchisp\windows-x64\wchisp.exe"
if not exist "%WCHISP%" (
  echo Cannot find %WCHISP%. Extract the whole zip before running this.
  goto end
)
echo Which firmware?
echo   1^) Keys only, no LEDs ^(osu_macropad.bin^)
echo   2^) Keys + RGB LED menu ^(osu_macropad_rgb.bin^)
choice /c 12 /n /m "Press 1 or 2: "
if errorlevel 2 (set "BIN=osu_macropad_rgb.bin") else (set "BIN=osu_macropad.bin")
echo.
echo Firmware: %BIN%
echo Now put the pad into programming mode ^(see INSTALLATION.md^).
echo Waiting for the CH552 bootloader... ^(close this window to cancel^)
set ATTEMPT=1
:wait
rem Detect the bootloader WITHOUT talking to it ("wchisp probe" sends a
rem command at once, which can hang a bootloader that is still starting).
call :present
if errorlevel 1 (
  timeout /t 1 /nobreak >nul
  goto wait
)
echo Bootloader found, flashing...
timeout /t 1 /nobreak >nul
"%WCHISP%" flash "%BIN%"
if not errorlevel 1 (
  echo.
  echo Done! Unplug the pad and plug it back in normally.
  goto end
)
echo.
if %ATTEMPT% GEQ 3 (
  echo Flashing failed 3 times. See the troubleshooting section of INSTALLATION.md.
  goto end
)
set /a ATTEMPT+=1
echo Flashing failed ^(the connection probably dropped^).
echo Unplug the pad and enter programming mode again; retrying ^(attempt %ATTEMPT% of 3^)...
:gone
call :present
if not errorlevel 1 (
  timeout /t 1 /nobreak >nul
  goto gone
)
goto wait

:present
powershell -NoProfile -Command "if (Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_(4348|1A86)&PID_55E0' }) { exit 0 } else { exit 1 }"
exit /b %errorlevel%

:end
echo.
pause
