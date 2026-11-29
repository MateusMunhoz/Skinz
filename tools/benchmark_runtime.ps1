[CmdletBinding()]
param(
    [ValidateRange(1, 3600)][int]$DurationSeconds = 30,
    [ValidateRange(250, 10000)][int]$IntervalMilliseconds = 1000,
    [string]$LoaderPath = (Join-Path (Split-Path $PSScriptRoot -Parent) 'build-remote\bin\Release\OfflineLauncher.exe'),
    [string]$OutputCsv
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $LoaderPath)) { throw 'Build the remote launcher or specify -LoaderPath.' }
$games = @(Get-Process cs2 -ErrorAction SilentlyContinue)
if ($games.Count -ne 1) { throw 'Start exactly one CS2 instance with the integration loaded before sampling.' }
$gameProcess = $games[0]
$gameProcess.Refresh()
$initialCpu = $gameProcess.TotalProcessorTime.TotalMilliseconds
$initialWorkingSet = $gameProcess.WorkingSet64
$timer = [Diagnostics.Stopwatch]::StartNew()
$samples = [Collections.Generic.List[object]]::new()

# --status checks that the DLL is already loaded. This tool never starts the game,
# loads an absent integration, changes profiles, or controls the player's input.
do {
    $statusText = (& $LoaderPath --status 2>&1 | Out-String).Trim()
    if ($LASTEXITCODE -ne 0) { throw "Integration status failed: $statusText" }
    $fields = @{}
    foreach ($match in [regex]::Matches($statusText, '(\w+)=(\d+)')) {
        $fields[$match.Groups[1].Value] = [long]$match.Groups[2].Value
    }
    if ($fields['integration'] -ne 1 -or $fields['PID'] -ne $gameProcess.Id) {
        throw 'The expected integration is not active in the sampled process.'
    }
    $gameProcess.Refresh()
    if ($gameProcess.HasExited) { throw 'CS2 exited during sampling.' }
    $samples.Add([pscustomobject]@{
        ElapsedSeconds = [math]::Round($timer.Elapsed.TotalSeconds, 3)
        PID = $gameProcess.Id
        ProcessCpuMilliseconds = $gameProcess.TotalProcessorTime.TotalMilliseconds
        WorkingSetMiB = [math]::Round($gameProcess.WorkingSet64 / 1MB, 2)
        LastScanUs = $fields['lastScanUs']
        MaximumReportedScanUs = $fields['maxScanUs']
        LastRefreshUs = $fields['lastRefreshUs']
        PageQueries = $fields['pageQueries']
        Scans = $fields['scans']
        RefreshAttempts = $fields['refreshAttempts']
        RefreshFailures = $fields['refreshFailures']
        CachedScans = $fields['cachedScans']
    })
    if ($timer.Elapsed.TotalSeconds -ge $DurationSeconds) { break }
    $remainingMilliseconds = ($DurationSeconds - $timer.Elapsed.TotalSeconds) * 1000
    Start-Sleep -Milliseconds ([math]::Max(1, [math]::Min($IntervalMilliseconds, $remainingMilliseconds)))
} while ($timer.Elapsed.TotalSeconds -le ($DurationSeconds + $IntervalMilliseconds / 1000))
$timer.Stop()
if ($OutputCsv) {
    $samples | Export-Csv -LiteralPath $OutputCsv -NoTypeInformation -Encoding UTF8 -NoClobber
}
$orderedScanTimes = @($samples | ForEach-Object LastScanUs | Sort-Object)
$p95Index = [math]::Max(0, [math]::Ceiling(0.95 * $orderedScanTimes.Count) - 1)
$first = $samples[0]
$last = $samples[$samples.Count - 1]
[pscustomobject]@{
    Samples = $samples.Count
    DurationSeconds = [math]::Round($timer.Elapsed.TotalSeconds, 3)
    AverageProcessCpuCorePercent = [math]::Round(($last.ProcessCpuMilliseconds - $initialCpu) / $timer.Elapsed.TotalMilliseconds * 100, 2)
    InitialWorkingSetMiB = [math]::Round($initialWorkingSet / 1MB, 2)
    FinalWorkingSetMiB = $last.WorkingSetMiB
    AverageSampledScanUs = [math]::Round(($orderedScanTimes | Measure-Object -Average).Average, 2)
    P95SampledScanUs = $orderedScanTimes[$p95Index]
    MaximumReportedScanUs = $last.MaximumReportedScanUs
    ScansDuringSamples = $last.Scans - $first.Scans
    RefreshAttemptsDuringSamples = $last.RefreshAttempts - $first.RefreshAttempts
    RefreshFailuresDuringSamples = $last.RefreshFailures - $first.RefreshFailures
    CachedScansDuringSamples = $last.CachedScans - $first.CachedScans
    FPSMeasured = $false
    GPUMeasured = $false
}
Write-Output 'Sampled scan times are snapshots, not every scan. CPU percentage is core-equivalent (100% = one logical core). Maxima may predate sampling. Engine/GPU frame time and FPS require a separate controlled capture.'
