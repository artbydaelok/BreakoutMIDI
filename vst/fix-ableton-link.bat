@echo off
rem ============================================================
rem  One-time fix: creates the link that lets Ableton find
rem  CaromVST. Double-click me and answer "Yes" to the prompt.
rem ============================================================

rem If not running as admin, relaunch self elevated (UAC prompt)
net session >nul 2>&1
if %errorlevel% neq 0 (
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)

set "LINK=C:\Program Files\VSTPlugins\CaromVST.vst3"
set "TARGET=%LOCALAPPDATA%\Programs\Common\VST3\CaromVST.vst3"

if not exist "%TARGET%" (
  echo ERROR: plugin not found at %TARGET%
  echo Run vst\build-deploy.bat first, then run me again.
  goto :end
)

if exist "%LINK%" rmdir "%LINK%"
mklink /J "%LINK%" "%TARGET%"

if exist "%LINK%" (
  echo.
  echo  SUCCESS - Ableton can now find CaromVST.
  echo.
  echo  In Ableton:  Options ^> Preferences ^> Plug-Ins
  echo  then hold ALT and click "Rescan".
) else (
  echo.
  echo  FAILED - the link was not created. Tell Claude.
)

:end
echo.
pause
