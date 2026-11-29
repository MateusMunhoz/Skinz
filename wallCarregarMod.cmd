@echo off
rem Carrega a compilacao com as walls (glow, chams e ESP). As walls so funcionam em sessao local.
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0IniciarRemoto.ps1" -Build build-wall %*
if errorlevel 1 (
    echo.
    echo O carregamento nao terminou. Confira o motivo acima.
    pause
)
