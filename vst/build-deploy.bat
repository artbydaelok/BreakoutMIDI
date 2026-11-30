@echo off
rem ============================================================
rem  Build + deploy CaromVST (VST3) in one step.
rem  Double-click it, or run it from a terminal.
rem  Close Ableton first, or the copy will fail (file locked).
rem ============================================================
setlocal
set "CMAKE=C:\Program Files\CMake\bin\cmake.exe"
set "BUILD=%~dp0build"
set "SRC=%~dp0build\BreakoutMIDI_artefacts\Release\VST3\CaromVST.vst3"
set "DST=%LOCALAPPDATA%\Programs\Common\VST3\CaromVST.vst3"

echo.
echo === [1/2] Building Release ===
"%CMAKE%" --build "%BUILD%" --config Release --target BreakoutMIDI_All
if errorlevel 1 (
  echo.
  echo *** BUILD FAILED -- nothing deployed. ***
  goto :end
)

echo.
echo === [2/2] Deploying to %DST% ===
robocopy "%SRC%" "%DST%" /MIR /NJH /NJS /NDL /NP /R:2 /W:1 >nul
if %ERRORLEVEL% GEQ 8 (
  echo.
  echo *** DEPLOY FAILED -- is Ableton still open holding the plugin? ***
  goto :end
)

echo.
echo === Done. Reopen the plugin window in Ableton to see changes. ===

:end
echo.
pause
endlocal
