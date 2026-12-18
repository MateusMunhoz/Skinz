@echo off
rem Antes de carregar, confere o GitHub: se houver commit novo, baixa e compila. Falha ali nao bloqueia.
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Atualizar.ps1"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0IniciarRemoto.ps1" %*
if errorlevel 1 (
    echo.
    echo O carregamento nao terminou. Confira o motivo acima.
    pause
)
