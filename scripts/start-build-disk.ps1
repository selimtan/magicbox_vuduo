$ErrorActionPreference = 'Stop'
$taskOverlay = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f\root-write-overlay.qcow2'
$taskCheckpointPointer = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f\root-checkpoint-active.json'
$taskColdState = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f\root-cold-checkpoint-state.json'
if ((Test-Path -LiteralPath $taskOverlay) -or (Test-Path -LiteralPath $taskCheckpointPointer) -or (Test-Path -LiteralPath $taskColdState)) {
    & (Join-Path $PSScriptRoot 'start-root-overlay.ps1')
    exit
}
$vmRoot = 'H:\vuduo\magicbox-os\build-vm'
$disk = (Resolve-Path -LiteralPath "$vmRoot\system.qcow2").Path
if (!$disk.StartsWith('H:\vuduo\magicbox-os\build-vm\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Build disk is outside the workspace' }
$running = Get-CimInstance Win32_Process | Where-Object { $_.Name -in @('qemu-system-x86_64.exe','qemu-nbd.exe') -and $_.CommandLine -match 'magicbox|vuduo' }
if ($running) { throw 'A task process already has the build disk open' }
$arguments = @('--persistent','--bind=127.0.0.1','--port=22025','--export-name=magicbox','--format=qcow2',$disk)
$process = Start-Process -FilePath 'H:\vuduo\tools\qemu-native\qemu-nbd.exe' -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardError "$vmRoot\nbd-stderr.log" -RedirectStandardOutput "$vmRoot\nbd-stdout.log"
$process.Id | Set-Content -LiteralPath "$vmRoot\nbd.pid"
Write-Output "Task build disk available on localhost port 22025, PID $($process.Id)"
