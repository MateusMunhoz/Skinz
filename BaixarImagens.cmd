@echo off
rem Downloads the small skin pictures (guns, knives, gloves, agents) into data\thumbs.
rem Extra options go straight to the script, e.g.:  BaixarImagens.cmd -Width 96
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0BaixarImagens.ps1" %*
if errorlevel 1 (
    echo.
    echo Some images did not download. Run this file again to retry only those.
)
pause
