@echo off
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0IniciarRemoto.ps1" %*
if errorlevel 1 (
    echo.
    echo O carregamento nao terminou. Confira o motivo acima.
    pause
)
