# Localiza o cs2.exe em qualquer biblioteca Steam da maquina.
# Ordem: CS2 ja aberto -> bibliotecas listadas em libraryfolders.vdf -> raiz da Steam.
function Find-CS2Executable {
    $relative = 'steamapps\common\Counter-Strike Global Offensive\game\bin\win64\cs2.exe'
    $candidates = New-Object System.Collections.Generic.List[string]

    $running = Get-CimInstance Win32_Process -Filter "Name='cs2.exe'" -ErrorAction SilentlyContinue |
        Where-Object ExecutablePath | Select-Object -First 1
    if ($running) { $candidates.Add($running.ExecutablePath) }

    $steamRoots = New-Object System.Collections.Generic.List[string]
    foreach ($key in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam') {
        $props = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
        if ($props.SteamPath) { $steamRoots.Add($props.SteamPath) }
        if ($props.InstallPath) { $steamRoots.Add($props.InstallPath) }
    }

    foreach ($root in $steamRoots) {
        $vdf = Join-Path $root 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdf) {
            foreach ($line in Select-String -LiteralPath $vdf -Pattern '"path"\s+"([^"]+)"') {
                $library = $line.Matches[0].Groups[1].Value -replace '\\\\', '\'
                $candidates.Add((Join-Path $library $relative))
            }
        }
        $candidates.Add((Join-Path $root $relative))
    }

    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return [IO.Path]::GetFullPath($candidate) }
    }
    return $null
}
