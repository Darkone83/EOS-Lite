@echo off
rem Starts EOS Lite Manager. The first start downloads what it needs.
cd /d "%~dp0"
where py >nul 2>nul && (py -3 eos_lite_manager.py %* & goto end)
where python >nul 2>nul && (python eos_lite_manager.py %* & goto end)
echo Python is not installed. Get version 3.9 or later from https://www.python.org/downloads/
pause
exit /b 1
:end
if errorlevel 1 pause
