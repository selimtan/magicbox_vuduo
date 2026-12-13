$ErrorActionPreference = 'Stop'
$taskRoot = 'H:\vuduo\magicbox-os'
$cacheRoot = Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f'
$migration = Get-Content -LiteralPath "$cacheRoot\local-build-migration.json" -Raw | ConvertFrom-Json
if ($migration.remote_service_inactive -ne $true -or $migration.remote_filesystems_unmounted -ne $true -or $migration.remote_nbd_disconnected -ne $true) {
    throw 'The remote build must be stopped and both volumes cleanly detached first'
}
$detachedAt = if ($migration.detached_at -is [DateTime]) { [DateTimeOffset]$migration.detached_at } else { [DateTimeOffset]::Parse($migration.detached_at, [Globalization.CultureInfo]::InvariantCulture) }
if (([DateTimeOffset]::UtcNow - $detachedAt).TotalMinutes -gt 15) {
    throw 'Remote detach evidence is too old; revalidate before opening the disks'
}
$rootOverlay = "$cacheRoot\root-write-overlay.qcow2"
$fastOverlay = "$cacheRoot\fast-work-overlay.qcow2"
foreach ($entry in @(@{Id=77808; Path=$rootOverlay; Port=22025}, @{Id=73124; Path=$fastOverlay; Port=22027})) {
    $owner = Get-CimInstance Win32_Process -Filter "ProcessId=$($entry.Id)"
    if (!$owner -or $owner.Name -ne 'qemu-nbd.exe' -or !$owner.CommandLine.Contains($entry.Path)) {
        throw 'The expected local cache owner changed; inspect before continuing'
    }
    if (!(Test-Path -LiteralPath $entry.Path)) { throw 'A required current write layer is missing' }
}
if (Get-CimInstance Win32_Process -Filter "Name='qemu-system-x86_64.exe'" | Where-Object {$_.CommandLine -match 'magicbox-build'}) {
    throw 'A local build VM is already running'
}
if (Get-NetTCPConnection -State Listen -LocalPort 22022,22023 -ErrorAction SilentlyContinue) {
    throw 'The local build SSH or QMP port is already occupied'
}
$qemuArgs = @('-name','magicbox-build-local-cached','-machine','q35','-accel','tcg,thread=multi','-cpu','max','-smp','4','-m','6144',
    '-display','none','-monitor','none','-serial',"file:$taskRoot/build-vm/console-local-cached.log",
    '-qmp','tcp:127.0.0.1:22023,server=on,wait=off',
    '-kernel',"$taskRoot/downloads/vm-vmlinuz-kvm",'-initrd',"$taskRoot/downloads/vm-initrd-kvm",
    '-append','"root=/dev/vda1 ro console=ttyS0 net.ifnames=0"',
    '-drive','file=nbd://127.0.0.1:22025/magicbox,format=raw,if=virtio',
    '-drive','file=nbd://127.0.0.1:22027/magicbox-fast-tmp,format=raw,if=virtio,discard=unmap',
    '-drive',"file=$taskRoot/build-vm/seed.iso,format=raw,if=virtio,readonly=on",
    '-netdev','user,id=network,hostfwd=tcp:127.0.0.1:22022-:22','-device','virtio-net-pci,netdev=network',
    '-object','rng-builtin,id=rng0','-device','virtio-rng-pci,rng=rng0')
$localVm = Start-Process -FilePath 'H:\vuduo\tools\qemu-native\qemu-system-x86_64.exe' -ArgumentList $qemuArgs -WindowStyle Hidden -PassThru -RedirectStandardError "$taskRoot\build-vm\local-cached-stderr.log" -RedirectStandardOutput "$taskRoot\build-vm\local-cached-stdout.log"
$localVm.Id | Set-Content -LiteralPath "$taskRoot\build-vm\local-cached.pid"
Write-Output "Local cached build VM started: PID $($localVm.Id); 4 vCPU, 6 GiB RAM; all block traffic stays on 127.0.0.1"
