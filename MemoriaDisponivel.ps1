# Memoria virtual (commit) que o Windows ainda consegue entregar ao CS2.
#
# FreeVirtualMemory so conta o pagefile no tamanho ATUAL. Com tamanho maximo maior
# (ou gerenciado pelo sistema), o Windows aumenta o pagefile sob demanda, entao o
# espaco real e: commit livre agora + quanto cada pagefile ainda pode crescer,
# limitado ao espaco livre no disco dele. Contar so o atual bloqueava o jogo a toa.
function Get-CommitHeadroom {
    $os = Get-CimInstance Win32_OperatingSystem
    $freeNow = [double]$os.FreeVirtualMemory * 1KB
    $ram = [double]$os.TotalVisibleMemorySize * 1KB
    $automatic = (Get-CimInstance Win32_ComputerSystem).AutomaticManagedPagefile
    $settings = @(Get-CimInstance Win32_PageFileSetting -ErrorAction SilentlyContinue)
    $growth = 0.0
    foreach ($file in @(Get-CimInstance Win32_PageFileUsage -ErrorAction SilentlyContinue)) {
        $allocated = [double]$file.AllocatedBaseSize * 1MB
        $drive = Split-Path -Qualifier $file.Name
        $disk = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='$drive'" -ErrorAction SilentlyContinue
        if (-not $disk) { continue }
        $setting = $settings | Where-Object { $_.Name -ieq $file.Name } | Select-Object -First 1
        if (-not $automatic -and $setting -and $setting.MaximumSize -gt 0) {
            $maximum = [double]$setting.MaximumSize * 1MB
        } else {
            # Gerenciado pelo sistema: ate 3x a RAM (minimo 4 GiB), no maximo 1/8 do volume.
            $maximum = [math]::Min([math]::Max(3 * $ram, 4GB), [double]$disk.Size / 8)
        }
        # Deixa 1 GiB livre no disco: o pagefile nao deve encher o volume.
        $diskRoom = [math]::Max([double]0, [double]$disk.FreeSpace - 1GB)
        $growth += [math]::Max([double]0, [math]::Min($maximum - $allocated, $diskRoom))
    }
    [pscustomobject]@{
        FreeNowGiB = [math]::Round($freeNow / 1GB, 1)
        GrowthGiB  = [math]::Round($growth / 1GB, 1)
        TotalGiB   = [math]::Round(($freeNow + $growth) / 1GB, 1)
        FreeRamGiB = [math]::Round([double]$os.FreePhysicalMemory * 1KB / 1GB, 1)
    }
}
