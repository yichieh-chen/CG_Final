@echo off
rem Measures every performance trick and the three qualities on this computer, and opens the report.
rem It takes about two minutes. Please leave the window in front.
cd /d "%~dp0"
SeaTrain.exe --benchmark benchmark.txt %*
if errorlevel 1 (
    pause
    exit /b 1
)
if "%~1"=="" start notepad benchmark.txt
