@echo off
rem Alien Arena: join a server (docs/windows/README.txt).
cd /d "%~dp0"
set /p ADDR=Server address (from the host): 
if "%ADDR%"=="" (
  echo No address given.
  pause
  exit /b 1
)
Client.exe --connect %ADDR%
if errorlevel 1 pause
