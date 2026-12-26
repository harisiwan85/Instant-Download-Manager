@echo off
rem Registers the Instant Download Manager native messaging host for Chrome, Edge, Brave and Chromium.
setlocal
set HOST=%~dp0..\build\InstantDownloadManagerHost.exe
if not exist "%HOST%" (
  echo InstantDownloadManagerHost.exe not found. Build the app first ^(build.bat^).
  exit /b 1
)
"%HOST%" --register
endlocal
