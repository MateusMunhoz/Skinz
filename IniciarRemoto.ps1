# -Build escolhe qual compilacao carregar: build-remote (so o skin changer, CarregarMod.cmd) ou
# build-wall (com glow, chams e ESP, wallCarregarMod.cmd).
param([string]$CS2Path, [string]$Build = 'build-remote')
$ErrorActionPreference = 'Stop'
if ($Build -notmatch '^build-[A-Za-z0-9_-]+$') { throw "Nome de compilacao invalido: $Build" }
$loaderPath = Join-Path $PSScriptRoot "$Build\bin\Release\OfflineLauncher.exe"
if (-not (Test-Path -LiteralPath $loaderPath)) { throw "Compile a versao $Build primeiro." }
if (-not $CS2Path) {
    . (Join-Path $PSScriptRoot 'EncontrarCS2.ps1')
    $CS2Path = Find-CS2Executable
}
if (-not $CS2Path -or -not (Test-Path -LiteralPath $CS2Path)) {
    throw 'CS2 nao encontrado automaticamente. Rode: CarregarMod.cmd -CS2Path "<pasta da Steam>\steamapps\common\Counter-Strike Global Offensive\game\bin\win64\cs2.exe"'
}
Write-Host "CS2: $CS2Path"
& $loaderPath --check $CS2Path
$checkExitCode = $LASTEXITCODE
if ($checkExitCode -ne 0) {
    $binDirectory = Split-Path -Parent $CS2Path
    $steamInfo = Join-Path $binDirectory '..\..\csgo\steam.inf'
    $patch = Select-String -LiteralPath $steamInfo -Pattern '^PatchVersion=([^\s]+)\s*$' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($patch) {
        [Console]::Error.WriteLine("Versao instalada do CS2: $($patch.Matches[0].Groups[1].Value)")
    }
    [Console]::Error.WriteLine('A verificacao de compatibilidade falhou. O carregamento foi interrompido.')
    exit $checkExitCode
}
# CS2 aberto por este script. Se a DLL ou o menu falharem, ele e fechado: o jogo so
# fica aberto com o menu dentro. Um CS2 que ja estava aberto antes nunca e fechado.
$launchedGame = $null
try {
    $runningGame = @(Get-CimInstance Win32_Process -Filter "Name='cs2.exe'")
    if ($runningGame.Count -gt 1) { throw 'Ha mais de um CS2 aberto. Encerre a instancia extra.' }
    if ($runningGame.Count -eq 1) {
        $arguments = $runningGame[0].CommandLine
        if ($arguments -match '(?i)(?:^|\s)"?--?insecure"?(?:\s|$)') { throw 'Esta sessao usa -insecure/--insecure. Remova essa opcao nas propriedades do CS2 na Steam e reinicie o jogo.' }
        if ($arguments -notmatch '(?i)(?:^|\s)-allow_third_party_software(?:\s|$)') {
            throw 'Esta sessao nao permite software de terceiros. Feche o CS2 e execute este atalho novamente para o teste documentado pela Valve.'
        }
        $game = Get-Process -Id $runningGame[0].ProcessId
    } else {
        . (Join-Path $PSScriptRoot 'MemoriaDisponivel.ps1')
        $memory = Get-CommitHeadroom
        if ($memory.FreeRamGiB -lt 3 -or $memory.TotalGiB -lt 11) {
            throw "Memoria insuficiente: RAM livre $($memory.FreeRamGiB) GiB; memoria virtual $($memory.TotalGiB) GiB ($($memory.FreeNowGiB) livres + $($memory.GrowthGiB) de crescimento do pagefile). Minimos: 3 GiB RAM e 11 GiB virtuais. Feche programas pesados ou aumente o tamanho maximo do arquivo de paginacao. Nenhum aplicativo foi encerrado."
        }
        $steamPath = (Get-ItemProperty -LiteralPath 'HKCU:\Software\Valve\Steam' -Name SteamExe).SteamExe
        if (-not (Test-Path -LiteralPath $steamPath)) { throw 'Steam nao encontrado. Abra o jogo pela biblioteca Steam antes de carregar a DLL.' }
        Start-Process -FilePath $steamPath -ArgumentList '-applaunch 730 -allow_third_party_software' -WindowStyle Hidden
        $game = $null
        $firstSeen = $null
        $launchDeadline = (Get-Date).AddSeconds(120)
        do {
            $launchedGames = @(Get-CimInstance Win32_Process -Filter "Name='cs2.exe'")
            if ($launchedGames.Count -gt 1) { throw 'Ha mais de um CS2 aberto. Encerre a instancia extra.' }
            if ($launchedGames.Count -eq 1) {
                if (-not $launchedGame) { $launchedGame = Get-Process -Id $launchedGames[0].ProcessId -ErrorAction SilentlyContinue }
                if (-not $firstSeen) { $firstSeen = Get-Date }
                $launchedPath = $launchedGames[0].ExecutablePath
                if (-not $launchedPath) {
                    # Logo apos a criacao (ou se a Steam roda como administrador) o Windows
                    # ainda nao informa o caminho. Espera um pouco antes de seguir sem ele.
                    if (((Get-Date) - $firstSeen).TotalSeconds -lt 15) { Start-Sleep -Milliseconds 500; continue }
                    Write-Warning 'Nao foi possivel ler o caminho do CS2 aberto; seguindo mesmo assim.'
                } elseif ([IO.Path]::GetFullPath($launchedPath) -ine [IO.Path]::GetFullPath($CS2Path)) {
                    throw "Steam abriu outra instalacao do CS2 ($launchedPath). Informe -CS2Path com esse caminho."
                }
                $game = Get-Process -Id $launchedGames[0].ProcessId
                if ($launchedGames[0].CommandLine -match '(?i)(?:^|\s)"?--?insecure"?(?:\s|$)') {
                    throw 'Steam adicionou -insecure/--insecure pelas opcoes salvas. Remova essa opcao nas propriedades do CS2 e reinicie. A DLL nao foi carregada.'
                }
            } else { Start-Sleep -Milliseconds 250 }
        } until ($game -or (Get-Date) -gt $launchDeadline)
        if (-not $game) { throw 'Steam ainda nao iniciou o CS2. Confira a biblioteca Steam.' }
    }
    $deadline = (Get-Date).AddSeconds(120)
    do {
        $game.Refresh()
        if ($game.HasExited) { throw 'O CS2 encerrou antes do carregamento.' }
        $ready = $false
        try {
            $modules = @($game.Modules | ForEach-Object ModuleName)
            $ready = $modules -contains 'client.dll' -and $modules -contains 'engine2.dll' -and $game.MainWindowHandle -ne 0
        } catch { $ready = $false }
        if (-not $ready) { Start-Sleep -Milliseconds 250 }
    } until ($ready -or (Get-Date) -gt $deadline)
    if (-not $ready) { throw 'O CS2 ainda nao ficou pronto. Aguarde carregar antes de tentar novamente.' }
    & $loaderPath
    if ($LASTEXITCODE -eq 3) { throw 'A DLL carregou, mas o menu nao apareceu no jogo.' }
    if ($LASTEXITCODE -ne 0) { throw 'A DLL nao inicializou. A mensagem acima descreve a falha; a pintura ainda nao pode ser aplicada.' }
} catch {
    if ($launchedGame) {
        $launchedGame.Refresh()
        if (-not $launchedGame.HasExited) {
            [Console]::Error.WriteLine('O mod nao entrou no jogo; fechando o CS2 que este atalho abriu.')
            Stop-Process -Id $launchedGame.Id -Force -ErrorAction SilentlyContinue
        }
    } elseif ($game) {
        [Console]::Error.WriteLine('O CS2 ja estava aberto antes do atalho e foi mantido aberto.')
    }
    throw
}
