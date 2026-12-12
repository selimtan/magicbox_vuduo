param([switch]$PrepareOnly)
$ErrorActionPreference = 'Stop'
$taskVmRoot = 'H:\vuduo\magicbox-os\build-vm'
$taskCacheRoot = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f'
$taskCheckpointPointer = Join-Path $taskCacheRoot 'fast-checkpoint-active.json'
if (Test-Path -LiteralPath $taskCheckpointPointer) {
    $taskCheckpoint = Get-Content -LiteralPath $taskCheckpointPointer -Raw | ConvertFrom-Json
    $taskBase = (Resolve-Path -LiteralPath $taskCheckpoint.new_base).Path
    $taskBaseParent = Split-Path -Parent $taskBase
    if ($taskCheckpoint.stage -ne 'ready-to-start' -or $taskCheckpoint.logical_compare_passed -ne $true -or
        $taskCheckpoint.original_archived -ne $true -or $taskCheckpoint.original_overlay_replaced -ne $true -or
        $taskCheckpoint.virtual_bytes -ne 42949672960 -or
        (Split-Path -Parent $taskBaseParent) -ne $taskVmRoot -or
        (Split-Path -Leaf $taskBaseParent) -notmatch '^fast-checkpoint-[A-Za-z0-9-]+$' -or
        (Split-Path -Leaf $taskBase) -ne 'base.qcow2' -or
        (Get-FileHash -LiteralPath $taskBase -Algorithm SHA256).Hash.ToLowerInvariant() -ne $taskCheckpoint.new_base_sha256) {
        throw 'Unexpected or unverified local fast checkpoint'
    }
} else {
    $taskBase = (Resolve-Path -LiteralPath (Join-Path $taskVmRoot 'fast-work-base.qcow2')).Path
    if ($taskBase -ne 'H:\vuduo\magicbox-os\build-vm\fast-work-base.qcow2') { throw 'Unexpected fast backing disk' }
}
$taskOverlay = Join-Path $taskCacheRoot 'fast-work-overlay.qcow2'
$taskRelocationFile = Join-Path $taskCacheRoot 'fast-local-relocation.json'
if (Test-Path -LiteralPath $taskRelocationFile) {
    $taskRelocation = Get-Content -LiteralPath $taskRelocationFile -Raw | ConvertFrom-Json
    $taskCurrent = Get-Content -LiteralPath (Join-Path $taskCacheRoot 'fast-overlay-state.json') -Raw | ConvertFrom-Json
    if ($taskRelocation.copied_and_verified -ne $true -or $taskRelocation.original -ne $taskOverlay -or
        $taskRelocation.destination -ne (Join-Path $taskVmRoot 'fast-work-overlay-local.qcow2') -or
        $taskCurrent.overlay -ne $taskRelocation.destination -or (Test-Path -LiteralPath $taskOverlay) -or
        !(Test-Path -LiteralPath $taskRelocation.destination)) { throw 'Inspect the local fast-disk relocation before starting' }
    $taskOverlay = $taskRelocation.destination
}
$taskOldDisk = Join-Path $taskCacheRoot 'tmp.qcow2'
$taskMigration = Get-Content -LiteralPath (Join-Path $taskCacheRoot 'fast-cold-migration-state.json') -Raw | ConvertFrom-Json
if ((!(Test-Path -LiteralPath $taskCheckpointPointer) -and $taskMigration.backing -ne $taskBase) -or $taskMigration.logical_copy_verified -ne $true -or
    $taskMigration.expanded_virtual_bytes -ne 42949672960 -or $taskMigration.original_source_removed -ne $true -or
    (Test-Path -LiteralPath $taskOldDisk)) { throw 'The verified cold migration must finish before starting its cache' }
$taskOldPidFile = Join-Path $taskVmRoot 'fast-nbd.pid'
if (Test-Path -LiteralPath $taskOldPidFile) {
    $taskOldPid = [int](Get-Content -LiteralPath $taskOldPidFile -Raw).Trim()
    if (Get-Process -Id $taskOldPid -ErrorAction SilentlyContinue) { throw 'Unmount/disconnect the fast disk and stop its old NBD process first' }
}
$taskOwners = @(Get-CimInstance Win32_Process -Filter "Name='qemu-nbd.exe' OR Name='qemu-system-x86_64.exe'" | Where-Object {
    $_.CommandLine -and ($_.CommandLine.IndexOf($taskBase,[StringComparison]::OrdinalIgnoreCase) -ge 0 -or
                        $_.CommandLine.IndexOf($taskOverlay,[StringComparison]::OrdinalIgnoreCase) -ge 0)
})
if ($taskOwners.Count) { throw 'The fast backing/cache disk already has a QEMU owner' }
if (Get-NetTCPConnection -LocalPort 22027 -State Listen -ErrorAction SilentlyContinue) { throw 'The fast-disk port is occupied' }
# This is a bounded SSD cache of the larger HDD-backed volume. The build
# observer enforces its 8 GiB host-space stop independently of guest capacity.
if ((Get-Volume -DriveLetter ([IO.Path]::GetPathRoot($taskOverlay).Substring(0,1))).SizeRemaining -lt 9GB -or
    (Get-Volume -DriveLetter C).SizeRemaining -lt 4GB) { throw 'Insufficient local cache safety margin' }
$taskQemuRoot = 'H:\vuduo\tools\qemu-native'
$taskImageTool = Join-Path $taskQemuRoot 'qemu-img.exe'
$taskBaseInfo = (& $taskImageTool info --output=json $taskBase | Out-String) | ConvertFrom-Json
if ($LASTEXITCODE -or $taskBaseInfo.format -ne 'qcow2' -or $taskBaseInfo.'virtual-size' -ne 42949672960 -or
    $taskBaseInfo.'backing-filename') { throw 'Unexpected standalone fast backing format/size' }
& $taskImageTool check -q -f qcow2 $taskBase
if ($LASTEXITCODE) { throw 'Fast backing metadata check failed' }
if (!(Test-Path -LiteralPath $taskOverlay)) {
    & $taskImageTool create -f qcow2 -F qcow2 -b $taskBase $taskOverlay
    if ($LASTEXITCODE) { throw 'Could not create the fast write cache' }
}
$taskOverlayInfo = (& $taskImageTool info --output=json $taskOverlay | Out-String) | ConvertFrom-Json
if ($LASTEXITCODE -or $taskOverlayInfo.format -ne 'qcow2' -or $taskOverlayInfo.'virtual-size' -ne 42949672960 -or
    $taskOverlayInfo.'backing-filename-format' -ne 'qcow2' -or
    [IO.Path]::GetFullPath($taskOverlayInfo.'full-backing-filename') -ne $taskBase) { throw 'Unexpected fast cache backing chain' }
& $taskImageTool check -q -f qcow2 $taskOverlay
if ($LASTEXITCODE) { throw 'Fast cache metadata check failed' }
if ($PrepareOnly) {
    @{overlay=$taskOverlay;backing=$taskBase;virtual_bytes=42949672960;started=$false} | ConvertTo-Json -Compress
    exit
}
$taskOptions = 'driver=copy-on-read,file.driver=qcow2,file.file.filename='+$taskOverlay
$taskArgs = @('--persistent','--bind=127.0.0.1','--port=22027','--export-name=magicbox-fast-tmp','--discard=unmap','--image-opts',$taskOptions)
$taskProcess = Start-Process -FilePath (Join-Path $taskQemuRoot 'qemu-nbd.exe') -ArgumentList $taskArgs -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $taskCacheRoot 'fast-overlay-nbd-stderr.log') -RedirectStandardOutput (Join-Path $taskCacheRoot 'fast-overlay-nbd-stdout.log')
Start-Sleep -Milliseconds 300
$taskProcess.Refresh()
if ($taskProcess.HasExited) { throw 'Fast NBD server exited; inspect its stderr before reconnecting' }
$taskProcess.Id | Set-Content -LiteralPath $taskOldPidFile
$taskProcess.Id | Set-Content -LiteralPath (Join-Path $taskCacheRoot 'nbd.pid')
$taskOverlay | Set-Content -LiteralPath (Join-Path $taskVmRoot 'fast-disk-path.txt')
@{overlay=$taskOverlay;backing=$taskBase;virtual_bytes=42949672960;nbd_pid=$taskProcess.Id;port=22027;backing_read_only=$true;copy_on_read=$true;discard_unmap=$true} | ConvertTo-Json -Compress | Set-Content -LiteralPath (Join-Path $taskCacheRoot 'fast-overlay-state.json')
Write-Output "Fast work cache exported on localhost 22027, PID $($taskProcess.Id)"
