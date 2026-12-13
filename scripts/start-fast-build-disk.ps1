$ErrorActionPreference = 'Stop'
$taskFastRoot = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f'
if (Test-Path -LiteralPath (Join-Path $taskFastRoot 'fast-work-overlay.qcow2')) {
    & (Join-Path $PSScriptRoot 'start-fast-overlay.ps1')
    exit
}
$taskDisk = (Resolve-Path -LiteralPath (Join-Path $taskFastRoot 'tmp.qcow2')).Path
$taskExpected = [IO.Path]::GetFullPath((Join-Path $taskFastRoot 'tmp.qcow2'))
if ($taskDisk -ne $taskExpected) { throw 'Unexpected fast build disk path' }
$taskAdditional = [Math]::Max(0,12GB+64MB-(Get-Item -LiteralPath $taskDisk).Length)
if ((Get-Volume -DriveLetter C).SizeRemaining -lt (8GB+$taskAdditional)) { throw 'Insufficient SSD safety margin for the 12 GiB work volume' }
$taskExisting = Get-CimInstance Win32_Process | Where-Object { $_.Name -in @('qemu-nbd.exe','qemu-system-x86_64.exe') -and $_.CommandLine -and $_.CommandLine.IndexOf($taskDisk,[StringComparison]::OrdinalIgnoreCase) -ge 0 }
if ($taskExisting) { throw 'The fast build volume is already open' }
if (Get-NetTCPConnection -LocalPort 22027 -State Listen -ErrorAction SilentlyContinue) { throw 'The task fast-disk port is occupied' }
# The Windows runtime reuses discarded qcow2 clusters, but does not return
# their physical host allocation. Tested on a separate non-OS NBD fixture.
$taskArgs = @('--persistent','--bind=127.0.0.1','--port=22027','--export-name=magicbox-fast-tmp','--discard=unmap','--format=qcow2',$taskDisk)
$taskProcess = Start-Process -FilePath 'H:\vuduo\tools\qemu-native\qemu-nbd.exe' -ArgumentList $taskArgs -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $taskFastRoot 'nbd-stderr.log') -RedirectStandardOutput (Join-Path $taskFastRoot 'nbd-stdout.log')
$taskProcess.Id | Set-Content -LiteralPath (Join-Path $taskFastRoot 'nbd.pid')
$taskProcess.Id | Set-Content -LiteralPath 'H:\vuduo\magicbox-os\build-vm\fast-nbd.pid'
$taskDisk | Set-Content -LiteralPath 'H:\vuduo\magicbox-os\build-vm\fast-disk-path.txt'
Write-Output "Task fast build disk on localhost port 22027, PID $($taskProcess.Id)"
