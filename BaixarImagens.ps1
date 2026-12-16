# Downloads the small preview images (guns, knives, gloves, agents) used by the menu.
# Only the Steam CDN is contacted, and it resizes server-side, so each image is ~10-15 KB
# instead of ~180 KB. Safe to re-run: files that already exist are skipped.
param(
    [int]$Width = 112,          # 112x84 is still easy to recognise; 96 = smaller, 128 = sharper
    [int]$Parallel = 24,        # simultaneous downloads
    [int]$Limit = 0,            # 0 = everything (a small number is handy for a quick test)
    [string]$Out = ''
)
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
[Net.ServicePointManager]::DefaultConnectionLimit = 64
Add-Type -AssemblyName System.Net.Http

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Out) { $Out = Join-Path $root 'data\thumbs' }
$Height = [int][math]::Round($Width * 0.75)
$suffix = "/${Width}fx${Height}f"
$cdn = 'https://community.akamai.steamstatic.com/'
$snapshotUrl = 'https://raw.githubusercontent.com/ByMykel/CSGO-API/main/public/api/en/skins.json'

function Read-Json($path) { Get-Content -LiteralPath $path -Raw -Encoding UTF8 | ConvertFrom-Json }
function Add-Job($key, $url) {
    if (-not $url -or -not $url.StartsWith($cdn)) { return }
    if ($url -notmatch '/\d+fx\d+f$') { $url += $suffix }
    $script:jobs[$key] = $url
}

New-Item -ItemType Directory -Force -Path $Out | Out-Null
$script:jobs = [ordered]@{}

Write-Host 'Reading the catalogs...'
$agents = (Read-Json (Join-Path $root 'data\agents.json')).agents
foreach ($agent in $agents) {
    $slot = if ($agent.team -eq 2) { 60001 } else { 60002 }
    Add-Job "${slot}_$($agent.definition)" $agent.image
}
foreach ($glove in (Read-Json (Join-Path $root 'data\gloves.json')).skins) {
    Add-Job "$($glove.definition)_$($glove.paint)" $glove.image
}

# Gun and knife pictures come from a public index (about 5 MB, downloaded once).
$snapshot = Join-Path $env:TEMP 'fishnig-skins-snapshot.json'
if (-not (Test-Path $snapshot) -or ((Get-Item $snapshot).Length -lt 1MB)) {
    Write-Host 'Downloading the skin index (5 MB)...'
    Invoke-WebRequest -UseBasicParsing -Uri $snapshotUrl -OutFile $snapshot
}
$urlOf = @{}
foreach ($entry in (Read-Json $snapshot)) {
    if (-not $entry.weapon -or -not $entry.image) { continue }
    $paint = if ($entry.paint_index) { [int]$entry.paint_index } else { 0 }
    $key = "$([int]$entry.weapon.weapon_id)_$paint"
    if (-not $urlOf.ContainsKey($key)) { $urlOf[$key] = $entry.image }
}
$missing = 0
foreach ($skin in (Read-Json (Join-Path $root 'data\skins.json')).skins) {
    $key = "$($skin.weapon)_$($skin.paint)"
    if ($urlOf.ContainsKey($key)) { Add-Job $key $urlOf[$key] } else { $missing++ }
}

$todo = @($script:jobs.Keys | Where-Object { -not (Test-Path (Join-Path $Out "$_.png")) })
if ($Limit -gt 0) { $todo = @($todo | Select-Object -First $Limit) }
Write-Host ("{0} images in the catalog, {1} still to download ({2}x{3}), {4} without a picture." -f `
    $script:jobs.Count, $todo.Count, $Width, $Height, $missing)

$client = New-Object System.Net.Http.HttpClient
$client.Timeout = [TimeSpan]::FromSeconds(30)
$client.DefaultRequestHeaders.UserAgent.ParseAdd('Fishnig-thumbs/1.0')
$pending = $todo
$total = $todo.Count
$done = 0; $bytes = 0L
for ($round = 1; $round -le 3 -and $pending.Count -gt 0; $round++) {
    $failed = New-Object System.Collections.Generic.List[string]
    for ($i = 0; $i -lt $pending.Count; $i += $Parallel) {
        $batch = $pending[$i..([math]::Min($i + $Parallel, $pending.Count) - 1)]
        $tasks = @{}
        foreach ($key in $batch) { $tasks[$key] = $client.GetByteArrayAsync($script:jobs[$key]) }
        try { [Threading.Tasks.Task]::WaitAll([Threading.Tasks.Task[]]@($tasks.Values)) } catch { }
        foreach ($key in $batch) {
            $task = $tasks[$key]
            $data = if ($task.Status -eq 'RanToCompletion') { $task.Result } else { $null }
            $isPng = $data -and $data.Length -gt 100 -and $data[0] -eq 0x89 -and $data[1] -eq 0x50
            if ($isPng) {
                $path = Join-Path $Out "$key.png"
                [IO.File]::WriteAllBytes("$path.part", $data)
                Move-Item -Force "$path.part" $path
                $done++; $bytes += $data.Length
            } else { $failed.Add($key) }
        }
        Write-Host ("  {0}/{1}  ({2:N1} MB)" -f $done, $total, ($bytes / 1MB))
    }
    $pending = @($failed)
    if ($pending.Count -gt 0 -and $round -lt 3) { Write-Host "  retrying $($pending.Count) that failed..."; Start-Sleep 2 }
}
$client.Dispose()

# index.json tells the menu where the pictures are.
$index = [ordered]@{}
Get-ChildItem -LiteralPath $Out -Filter '*.png' | Sort-Object Name | ForEach-Object { $index[$_.BaseName] = $_.Name }
$index | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Out 'index.json') -Encoding UTF8

$size = (Get-ChildItem -LiteralPath $Out -Filter '*.png' | Measure-Object Length -Sum).Sum
Write-Host ("Done: {0} new, {1} failed, {2} images in {3} ({4:N1} MB)." -f $done, $pending.Count, $index.Count, $Out, ($size / 1MB))
if ($pending.Count -gt 0) { exit 1 }
