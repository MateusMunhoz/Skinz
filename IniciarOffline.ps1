param([string]$CS2Path, [switch]$SemInsecure)
$ErrorActionPreference = 'Stop'
if (Get-Process cs2 -ErrorAction SilentlyContinue) {
    throw 'O CS2 ja esta aberto. Encerre-o para iniciar o mapa local, ou use OfflineLauncher.exe na sessao local.'
}
. (Join-Path $PSScriptRoot 'MemoriaDisponivel.ps1')
$memoryState = Get-CommitHeadroom
$freeCommitGiB = $memoryState.TotalGiB
$freeRamGiB = $memoryState.FreeRamGiB
# The recorded local CS2 runs committed 8-9 GiB before a system-wide resource
# exhaustion incident. Keep headroom; this is a launch guard, not an FPS claim.
if ($freeCommitGiB -lt 11 -or $freeRamGiB -lt 3) {
    throw "Memoria disponivel baixa: RAM $freeRamGiB GiB; memoria virtual $freeCommitGiB GiB. Libere recursos antes do teste (limites do script: 3 GiB RAM e 11 GiB virtuais livres). Nenhum aplicativo foi encerrado."
}
$localLoader = Join-Path $PSScriptRoot 'build-local\bin\Release\OfflineLauncher.exe'
if (-not (Test-Path -LiteralPath $localLoader)) { throw 'Compile o projeto em build-local primeiro.' }
if (-not $CS2Path) {
    . (Join-Path $PSScriptRoot 'EncontrarCS2.ps1')
    $CS2Path = Find-CS2Executable
}
if (-not $CS2Path -or -not (Test-Path -LiteralPath $CS2Path)) { throw 'CS2 nao encontrado automaticamente. Informe -CS2Path com o caminho do cs2.exe.' }
& $localLoader --check $CS2Path
if ($LASTEXITCODE -ne 0) { throw 'Versao do CS2 incompativel. Confira o motivo acima.' }
$launchArguments = '-novid -windowed +map de_dust2'
if (-not $SemInsecure) { $launchArguments = '-insecure ' + $launchArguments }
$localGame = Start-Process -FilePath $CS2Path -ArgumentList $launchArguments -WindowStyle Hidden -PassThru
# O jogo so fica aberto com o menu dentro: qualquer falha daqui em diante fecha o CS2 aberto acima.
try {
    $localDeadline = (Get-Date).AddSeconds(120)
    do {
        Start-Sleep -Milliseconds 250
        $localGame.Refresh()
        if ($localGame.HasExited) { throw 'O CS2 encerrou antes da inicializacao.' }
        $localReady = $false
        try {
            $localModules = @($localGame.Modules | ForEach-Object ModuleName)
            $localReady = $localModules -contains 'client.dll' -and $localModules -contains 'engine2.dll' -and $localGame.MainWindowHandle -ne 0
        } catch { $localReady = $false }
    } until ($localReady -or (Get-Date) -gt $localDeadline)
    if (-not $localReady) { throw 'O jogo nao ficou pronto em 120 s.' }
    & $localLoader
    if ($LASTEXITCODE -eq 3) { throw 'A DLL carregou, mas o menu nao apareceu no jogo.' }
    if ($LASTEXITCODE -ne 0) { throw 'A integracao recusou a inicializacao. Consulte a mensagem do carregador.' }
} catch {
    $localGame.Refresh()
    if (-not $localGame.HasExited) {
        [Console]::Error.WriteLine('O mod nao entrou no jogo; fechando o CS2.')
        Stop-Process -Id $localGame.Id -Force -ErrorAction SilentlyContinue
    }
    throw
}
