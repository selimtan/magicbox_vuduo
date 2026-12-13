# Standard OpenSSH carries the build disk; no custom Python byte proxy.
$ErrorActionPreference = 'Stop'
$taskRoot = 'H:\vuduo'
$knownHosts = (Resolve-Path -LiteralPath "$taskRoot\.magicbox-server-known-hosts").Path.Replace('\','/')
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class MagicBoxTunnelPower {
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern uint SetThreadExecutionState(uint flags);
}
'@
$previousState = [MagicBoxTunnelPower]::SetThreadExecutionState([uint32]2147483649)
if ($previousState -eq 0) { throw 'Cannot keep the active build connection awake' }
try {
    $PID | Set-Content -LiteralPath "$taskRoot\magicbox-os\build-vm\native-tunnel-owner.pid"
    & 'C:\Windows\System32\OpenSSH\ssh.exe' -N -T -R '127.0.0.1:22026:127.0.0.1:22025' `
        -o "UserKnownHostsFile=$knownHosts" -o 'StrictHostKeyChecking=yes' `
        -o 'ExitOnForwardFailure=yes' -o 'ServerAliveInterval=15' -o 'ServerAliveCountMax=40' `
        -o 'TCPKeepAlive=yes' -o 'PreferredAuthentications=password' -o 'PubkeyAuthentication=no' `
        -o 'NumberOfPasswordPrompts=1' -o 'LogLevel=VERBOSE' 'root@45.87.174.241'
    if ($LASTEXITCODE -ne 0) { throw "The native build tunnel ended: $LASTEXITCODE" }
}
finally {
    $null = [MagicBoxTunnelPower]::SetThreadExecutionState([uint32]2147483648)
}
