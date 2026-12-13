$ErrorActionPreference = 'Stop'
$vmRoot = 'H:\vuduo\magicbox-os\build-vm'
$qemuRoot = 'H:\vuduo\tools\qemu-native'
$disk = (Resolve-Path -LiteralPath "$vmRoot\system.qcow2").Path
if (!$disk.StartsWith('H:\vuduo\magicbox-os\build-vm\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Build VM disk is outside the workspace' }
$running = Get-CimInstance Win32_Process | Where-Object { $_.Name -eq 'qemu-system-x86_64.exe' -and $_.CommandLine -match 'magicbox-build' }
if ($running) { throw 'The build VM is already running; stop it before opening its disk again' }
$linux = wsl -d CPS1Dev1 -- pgrep -af 'qemu-system-x86_64 -name magicbox-build'
if ($LASTEXITCODE -eq 0) { throw "A Linux build VM still has the disk open: $linux" }
& "$qemuRoot\qemu-img.exe" rebase -u -f qcow2 -F qcow2 -b '../downloads/ubuntu-20.04-minimal-cloudimg-amd64.img' $disk
if ($LASTEXITCODE -ne 0) { throw 'Could not resolve the build VM backing image' }
$arguments = @('-name','magicbox-build-native','-machine','q35','-accel','tcg,thread=multi','-cpu','Nehalem','-smp','2','-m','2560',
    '-display','none','-monitor','none','-serial','file:H:/vuduo/magicbox-os/build-vm/console-native.log',
    '-qmp','tcp:127.0.0.1:22023,server=on,wait=off',
    '-drive','file=H:/vuduo/magicbox-os/build-vm/system.qcow2,format=qcow2,if=virtio',
    '-drive','file=H:/vuduo/magicbox-os/build-vm/seed.iso,format=raw,if=virtio,readonly=on',
    '-netdev','user,id=network,hostfwd=tcp:127.0.0.1:22022-:22','-device','virtio-net-pci,netdev=network',
    '-object','rng-builtin,id=rng0','-device','virtio-rng-pci,rng=rng0')
$process = Start-Process -FilePath "$qemuRoot\qemu-system-x86_64.exe" -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardError "$vmRoot\native-stderr.log" -RedirectStandardOutput "$vmRoot\native-stdout.log"
$process.Id | Set-Content -LiteralPath "$vmRoot\native.pid"
Write-Output "Native build VM started with PID $($process.Id)"
