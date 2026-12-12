param([switch]$PrepareOnly)
$ErrorActionPreference = 'Stop'
$taskVmRoot = 'H:\vuduo\magicbox-os\build-vm'
$taskCacheRoot = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f'
$taskCheckpointPointer = Join-Path $taskCacheRoot 'root-checkpoint-active.json'
$taskColdState = Join-Path $taskCacheRoot 'root-cold-checkpoint-state.json'
$taskCheckpoint = $null
$taskOffline = $null
if (Test-Path -LiteralPath $taskColdState) {
    $taskOffline = Get-Content -LiteralPath $taskColdState -Raw | ConvertFrom-Json
    if ($taskOffline.stage -notin @('new-overlay-verified-not-exported','activated-mounted-main-resumed') -or
        $taskOffline.original_overlay_removed -ne $true -or $taskOffline.new_overlay_verified -ne $true) {
        throw 'Offline root checkpoint is in progress; do not export an older selected backing'
    }
}
if (Test-Path -LiteralPath $taskCheckpointPointer) {
    $taskCheckpoint = Get-Content -LiteralPath $taskCheckpointPointer -Raw | ConvertFrom-Json
    if ($taskCheckpoint.schema -ne 1 -or $taskCheckpoint.virtual_bytes -ne 150323855360 -or
        $taskCheckpoint.logical_compare_passed -ne $true -or $taskCheckpoint.archive_verified -ne $true -or
        $taskCheckpoint.original_overlay_removed -ne $true -or
        $taskCheckpoint.new_base_sha256 -notmatch '^[0-9a-f]{64}$') { throw 'Incomplete root checkpoint proofs' }
    $taskBase = [IO.Path]::GetFullPath($taskCheckpoint.new_base)
    if ($taskOffline -and ($taskOffline.new_base -ne $taskBase -or
        $taskOffline.new_base_sha256 -ne $taskCheckpoint.new_base_sha256)) {
        throw 'Completed checkpoint state differs from the selected backing'
    }
    if ($taskBase -notmatch '^H:\\vuduo\\magicbox-os\\build-vm\\root-checkpoint-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{8}\\base\.qcow2$' -or
        (Resolve-Path -LiteralPath $taskBase).Path -ne $taskBase -or
        (Get-Item -LiteralPath $taskBase).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected checkpoint backing path' }
} else {
    if (Test-Path -LiteralPath $taskColdState) { throw 'Offline root checkpoint is in progress; do not export the old backing' }
    $taskBase = (Resolve-Path -LiteralPath (Join-Path $taskVmRoot 'system.qcow2')).Path
    if ($taskBase -ne 'H:\vuduo\magicbox-os\build-vm\system.qcow2') { throw 'Unexpected task backing disk' }
}
$taskOverlay = Join-Path $taskCacheRoot 'root-write-overlay.qcow2'
$taskQemuRoot = 'H:\vuduo\tools\qemu-native'
$taskImageTool = Join-Path $taskQemuRoot 'qemu-img.exe'
$taskOldPidFile = Join-Path $taskVmRoot 'nbd.pid'
if (Test-Path -LiteralPath $taskOldPidFile) {
    $taskOldPid = [int](Get-Content -LiteralPath $taskOldPidFile -Raw).Trim()
    if (Get-Process -Id $taskOldPid -ErrorAction SilentlyContinue) { throw 'Unmount/disconnect the remote task disk, then stop its old NBD process first' }
}
$taskOwners = @(Get-CimInstance Win32_Process -Filter "Name='qemu-nbd.exe' OR Name='qemu-system-x86_64.exe'" | Where-Object {
    $_.CommandLine -and ($_.CommandLine.IndexOf($taskBase,[StringComparison]::OrdinalIgnoreCase) -ge 0 -or $_.CommandLine.IndexOf($taskOverlay,[StringComparison]::OrdinalIgnoreCase) -ge 0)
})
if ($taskOwners.Count) { throw 'The task base/overlay already has a QEMU owner' }
if ($taskCheckpoint -and (Get-FileHash -LiteralPath $taskBase -Algorithm SHA256).Hash.ToLowerInvariant() -ne $taskCheckpoint.new_base_sha256) {
    throw 'The verified checkpoint backing changed'
}
$taskBaseJson = & $taskImageTool info --output=json $taskBase
if ($LASTEXITCODE) { throw 'The task base is not available for a safe overlay' }
$taskBaseInfo = $taskBaseJson | ConvertFrom-Json
if ($taskBaseInfo.format -ne 'qcow2' -or $taskBaseInfo.'virtual-size' -ne 150323855360) { throw 'Unexpected task base format/size' }
if ($taskCheckpoint -and $taskBaseInfo.'backing-filename') { throw 'The selected checkpoint must be standalone' }
if (!(Test-Path -LiteralPath $taskOverlay)) {
    # The existing watcher also stops only this task at <8 GiB host free space.
    if ((Get-Volume -DriveLetter C).SizeRemaining -lt 9GB) { throw 'Insufficient SSD margin for the task write overlay' }
    New-Item -ItemType Directory -Path $taskCacheRoot -Force | Out-Null
    & $taskImageTool create -f qcow2 -F qcow2 -b $taskBase $taskOverlay
    if ($LASTEXITCODE) { throw 'Could not create the task write overlay' }
}
$taskOverlayJson = & $taskImageTool info --output=json $taskOverlay
if ($LASTEXITCODE) { throw 'Could not inspect the task write overlay' }
$taskOverlayInfo = $taskOverlayJson | ConvertFrom-Json
if ($taskOverlayInfo.format -ne 'qcow2' -or $taskOverlayInfo.'virtual-size' -ne $taskBaseInfo.'virtual-size' -or
    $taskOverlayInfo.'backing-filename-format' -ne 'qcow2' -or
    [IO.Path]::GetFullPath($taskOverlayInfo.'full-backing-filename') -ne $taskBase) { throw 'Unexpected task overlay backing chain' }
& $taskImageTool check -q -f qcow2 $taskOverlay
if ($LASTEXITCODE) { throw 'The task overlay metadata check failed' }
if ($PrepareOnly) {
    @{overlay=$taskOverlay;backing=$taskBase;virtual_bytes=$taskOverlayInfo.'virtual-size';started=$false} | ConvertTo-Json -Compress
    exit
}
# Copy-on-read materializes only accessed backing clusters in the SSD overlay.
# It preserves the logical bytes and keeps the HDD backing file read-only.
$taskOptions = 'driver=copy-on-read,file.driver=qcow2,file.file.filename='+$taskOverlay
$taskArgs = @('--persistent','--bind=127.0.0.1','--port=22025','--export-name=magicbox','--image-opts',$taskOptions)
$taskProcess = Start-Process -FilePath (Join-Path $taskQemuRoot 'qemu-nbd.exe') -ArgumentList $taskArgs -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $taskCacheRoot 'root-nbd-stderr.log') -RedirectStandardOutput (Join-Path $taskCacheRoot 'root-nbd-stdout.log')
Start-Sleep -Milliseconds 300
$taskProcess.Refresh()
if ($taskProcess.HasExited) { throw 'The task root NBD server exited; inspect root-nbd-stderr.log before reconnecting' }
$taskProcess.Id | Set-Content -LiteralPath $taskOldPidFile
$taskOverlay | Set-Content -LiteralPath (Join-Path $taskVmRoot 'root-disk-path.txt')
@{overlay=$taskOverlay;backing=$taskBase;virtual_bytes=$taskOverlayInfo.'virtual-size';nbd_pid=$taskProcess.Id;port=22025;backing_read_only=$true;copy_on_read=$true} | ConvertTo-Json -Compress | Set-Content -LiteralPath (Join-Path $taskCacheRoot 'root-overlay-state.json')
Write-Output "Task root overlay exported on localhost 22025, PID $($taskProcess.Id)"
