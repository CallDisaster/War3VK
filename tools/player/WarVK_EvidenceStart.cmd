@echo off
rem WarVK: start Warcraft III with frame evidence on (it is off by default).
rem Put this file beside war3.exe and d3d9.dll and double-click it.
rem When a picture fault shows up, press Ctrl+Shift+C; the files go to WarVK\Evidence.
rem Frame evidence keeps recent frames in video memory (at most 1 GiB, at most
rem an eighth of the card's memory) and costs about 0.4 ms per frame.
rem Start the game normally again to turn it off.
rem "WarVK_EvidenceStart.cmd diag" also turns on the 64-bit renderer's depth
rem and big-texture diagnostics (they pause the GPU now and then; for a
rem report only). Their lines go to the renderer log.
setlocal
set "WARVK_D3D9_EVIDENCE=1"
set "WARVK_GAME_ARGS="
:warvk_args
if "%~1"=="" goto warvk_start
if /I "%~1"=="diag" (
  set "WARVK_D3D9_HOST_DIAG_DEPTH=1"
  set "WARVK_D3D9_HOST_DIAG_BIGTEX=1"
) else (
  set WARVK_GAME_ARGS=%WARVK_GAME_ARGS% %1
)
shift /1
goto warvk_args
:warvk_start
if not exist "%~dp0war3.exe" (
  echo [WarVK] war3.exe was not found next to this file: %~dp0
  pause
  exit /b 1
)
start "" /D "%~dp0" "%~dp0war3.exe"%WARVK_GAME_ARGS%
