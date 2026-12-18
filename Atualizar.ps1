# Atualiza o codigo a partir do GitHub e recompila build-remote quando ha commit novo.
# Chamado por CarregarMod.cmd antes de carregar o mod. Configure AtualizarConfig.txt.
# Falhas aqui (sem internet, repo errado) NAO impedem carregar a versao ja compilada.
param([switch]$Forcar)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$configPath = Join-Path $root 'AtualizarConfig.txt'
$stampPath  = Join-Path $root '.ultimo-commit'
$build      = Join-Path $root 'build-remote'

function Read-Config {
    $c = @{ repo = ''; branch = 'main' }
    if (Test-Path -LiteralPath $configPath) {
        foreach ($line in Get-Content -LiteralPath $configPath) {
            if ($line -match '^\s*(repo|branch)\s*=\s*(.+?)\s*$') { $c[$Matches[1]] = $Matches[2] }
        }
    }
    $c
}

function Find-CMake {
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($p in @("$env:ProgramFiles\CMake\bin\cmake.exe", "${env:ProgramFiles(x86)}\CMake\bin\cmake.exe")) {
        if (Test-Path -LiteralPath $p) { return $p }
    }
    $null
}
function Test-VisualCpp {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) { return $false }
    $found = & $vswhere -products '*' -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    [bool]$found
}
function Confirm-Install([string]$what) {
    $answer = Read-Host "$what nao esta instalado. Instalar agora? (S/N)"
    $answer -match '^\s*[sSyY]'
}
# Garante CMake e Visual Studio (C++). Pergunta antes de instalar. Retorna $false se faltar algo.
function Ensure-BuildTools {
    $needCMake = -not (Find-CMake)
    $needVS = -not (Test-VisualCpp)
    if (-not $needCMake -and -not $needVS) { return $true }
    $winget = Get-Command winget -ErrorAction SilentlyContinue
    if (-not $winget) {
        Write-Host '[atualizar] Faltam ferramentas e o winget nao foi encontrado. Instale manualmente:'
        if ($needCMake) { Write-Host '  CMake: https://cmake.org/download/' }
        if ($needVS) { Write-Host '  Visual Studio Build Tools (carga "Desenvolvimento para desktop com C++"): https://visualstudio.microsoft.com/downloads/' }
        return $false
    }
    if ($needCMake) {
        if (-not (Confirm-Install 'O CMake')) { return $false }
        & winget install --id Kitware.CMake -e --accept-package-agreements --accept-source-agreements
        if (-not (Find-CMake)) { Write-Host '[atualizar] A instalacao do CMake nao terminou.'; return $false }
    }
    if ($needVS) {
        if (-not (Confirm-Install 'O Visual Studio (Build Tools com C++, ~6 GB)')) { return $false }
        & winget install --id Microsoft.VisualStudio.2022.BuildTools -e --accept-package-agreements --accept-source-agreements `
            --override '--wait --passive --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'
        if (-not (Test-VisualCpp)) { Write-Host '[atualizar] A instalacao do Visual Studio nao terminou (pode precisar reiniciar o PC).'; return $false }
    }
    $true
}

try {
    $cfg = Read-Config
    if ($cfg.repo -notmatch '^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$') {
        Write-Host '[atualizar] Sem repositorio configurado em AtualizarConfig.txt (repo=dono/nome). Pulando.'
        exit 0
    }
    if ($cfg.branch -notmatch '^[A-Za-z0-9_./-]+$') { throw "Branch invalida: $($cfg.branch)" }
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $headers = @{ 'User-Agent' = 'SkinChanger-Atualizar'; 'Accept' = 'application/vnd.github.sha' }
    if ($env:GITHUB_TOKEN) { $headers['Authorization'] = "Bearer $env:GITHUB_TOKEN" } # repo privado (opcional)

    $remote = (Invoke-RestMethod -Uri "https://api.github.com/repos/$($cfg.repo)/commits/$($cfg.branch)" -Headers $headers -TimeoutSec 15).ToString().Trim()
    if ($remote -notmatch '^[0-9a-f]{40}$') { throw 'Resposta inesperada do GitHub.' }
    $local = if (Test-Path -LiteralPath $stampPath) { (Get-Content -LiteralPath $stampPath -Raw).Trim() } else { '' }
    $dll = Join-Path $build 'bin\Release\OfflineSkinChanger.dll'

    if (-not $Forcar -and $local -eq $remote -and (Test-Path -LiteralPath $dll)) {
        Write-Host "[atualizar] Ja esta na versao mais nova ($($remote.Substring(0,7)))."
        exit 0
    }

    Write-Host "[atualizar] Atualizacao encontrada ($($remote.Substring(0,7)))."
    if (-not (Ensure-BuildTools)) {
        Write-Host '[atualizar] Sem as ferramentas de compilacao, a atualizacao foi adiada. Seguindo com a versao atual.'
        exit 0
    }
    $cmakeExe = Find-CMake
    Write-Host '[atualizar] Baixando...'
    $work = Join-Path ([IO.Path]::GetTempPath()) ("skinchanger-upd-" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $work | Out-Null
    try {
        $zip = Join-Path $work 'src.zip'
        $zipHeaders = @{ 'User-Agent' = 'SkinChanger-Atualizar' }
        if ($env:GITHUB_TOKEN) { $zipHeaders['Authorization'] = "Bearer $env:GITHUB_TOKEN" }
        Invoke-WebRequest -Uri "https://api.github.com/repos/$($cfg.repo)/zipball/$remote" -Headers $zipHeaders -OutFile $zip -TimeoutSec 120
        Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $work 'x') -Force
        $top = Get-ChildItem -LiteralPath (Join-Path $work 'x') -Directory | Select-Object -First 1
        if (-not $top -or -not (Test-Path -LiteralPath (Join-Path $top.FullName 'CMakeLists.txt'))) { throw 'O zip baixado nao parece ser este projeto (sem CMakeLists.txt).' }

        # Copia por cima, sem apagar nada. Preserva builds, perfis (.ini) e a propria configuracao.
        & robocopy $top.FullName $root /E /XD 'build-*' '.git' /XF '*.ini' 'AtualizarConfig.txt' '.ultimo-commit' /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "Falha ao copiar os arquivos (robocopy $LASTEXITCODE)." }
    } finally {
        Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
    }

    Write-Host '[atualizar] Compilando (pode levar alguns minutos)...'
    if (-not (Test-Path -LiteralPath (Join-Path $build 'CMakeCache.txt'))) {
        & $cmakeExe -S $root -B $build -A x64 -DCS2_ALLOW_REMOTE_COSMETICS=ON
        if ($LASTEXITCODE -ne 0) { throw 'cmake (configurar) falhou.' }
    }
    & $cmakeExe --build $build --config Release -- /m /nr:false
    if ($LASTEXITCODE -ne 0) { throw 'A compilacao falhou. Mantendo a ultima versao compilada, se houver.' }

    Set-Content -LiteralPath $stampPath -Value $remote -Encoding ASCII
    Write-Host "[atualizar] Pronto: versao $($remote.Substring(0,7)) compilada."
} catch {
    [Console]::Error.WriteLine("[atualizar] $($_.Exception.Message)")
    [Console]::Error.WriteLine('[atualizar] Seguindo com a versao ja compilada.')
    exit 0
}
