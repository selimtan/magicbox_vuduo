# Activate only a fully verified offline task-root checkpoint; never a receiver image.
param([switch]$ResumeMetadataCommit)
$ErrorActionPreference = 'Stop'
$taskCache = [IO.Path]::GetFullPath((Join-Path $env:LOCALAPPDATA 'CodexBuildCache\magicbox-vuduo-01a1a15f'))
$taskSource = Join-Path $taskCache 'root-write-overlay.qcow2'
$taskStatePath = Join-Path $taskCache 'root-cold-checkpoint-state.json'
$taskPointerPath = Join-Path $taskCache 'root-checkpoint-active.json'
$taskImageTool = 'H:\vuduo\tools\qemu-native\qemu-img.exe'
$taskState = Get-Content -LiteralPath $taskStatePath -Raw | ConvertFrom-Json
if ($taskState.stage -ne 'verified-originals-retained' -or $taskState.child_pid -or
    $taskState.archive_verified -ne $true -or $taskState.logical_compare_passed -ne $true -or
    $taskState.original_base_unchanged -ne $true -or $taskState.repeated_source_archive_hashes_equal -ne $true -or
    $taskState.original_overlay_removed -ne $false -or $taskState.virtual_bytes -ne 150323855360) {
    throw 'Root checkpoint preparation has not completed successfully'
}
foreach ($taskProof in @('check-original_passed','check-archive_passed','check-original-base_passed',
                         'flatten_passed','check-new-base_passed',
                         'compare-original-to-new-base_passed')) {
    if ($taskState.$taskProof -ne $true) { throw "Missing completed checkpoint operation: $taskProof" }
}
if ([IO.Path]::GetFullPath($taskState.original_overlay) -ne $taskSource) {
    throw 'Unexpected original task-root chain'
}
$taskHasPriorPointer = $taskState.original_pointer_sha256 -match '^[0-9a-f]{64}$'
if ($taskHasPriorPointer) {
    if ($taskState.original_cloud_backing -or $taskState.'check-original-cloud_not_applicable' -ne $true -or
        $taskState.original_base -notmatch '^H:\\vuduo\\magicbox-os\\build-vm\\root-checkpoint-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{8}\\base\.qcow2$') {
        throw 'Unexpected selected checkpoint chain'
    }
} elseif ((Test-Path -LiteralPath $taskPointerPath) -or
    $taskState.original_base -ne 'H:\vuduo\magicbox-os\build-vm\system.qcow2' -or
    $taskState.original_cloud_backing -ne 'H:\vuduo\magicbox-os\downloads\ubuntu-20.04-minimal-cloudimg-amd64.img' -or
    $taskState.'check-original-cloud_passed' -ne $true) {
    throw 'Unexpected original task-root chain or selected pointer'
}
$taskDirectory = [IO.Path]::GetFullPath($taskState.directory)
if ($taskDirectory -notmatch '^H:\\vuduo\\magicbox-os\\build-vm\\root-checkpoint-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{8}$' -or
    (Get-Item -LiteralPath $taskDirectory).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected checkpoint directory' }
if ([IO.Path]::GetFullPath($taskState.archived_overlay) -ne (Join-Path $taskDirectory 'archived-overlay.qcow2') -or
    [IO.Path]::GetFullPath($taskState.new_base) -ne (Join-Path $taskDirectory 'base.qcow2')) { throw 'Unexpected checkpoint files' }

function Assert-TaskRootUnowned {
    $taskOwners = @(Get-CimInstance Win32_Process -Filter "Name='qemu-nbd.exe' OR Name='qemu-system-x86_64.exe' OR Name='qemu-img.exe'" | Where-Object {
        $_.CommandLine -and ($_.CommandLine.Contains('root-write-overlay.qcow2') -or
        $_.CommandLine.Contains($taskState.original_base) -or
        $_.CommandLine.Contains('system.qcow2') -or $_.CommandLine.Contains('ubuntu-20.04-minimal-cloudimg-amd64.img') -or
        $_.CommandLine.Contains($taskDirectory))
    })
    if ($taskOwners.Count) { throw 'A QEMU process still owns a root checkpoint file' }
    Get-Process -Id 73124,47988,67892,67964 -ErrorAction Stop | Out-Null
}

function Assert-TaskPriorPointer {
    if ($taskHasPriorPointer) {
        $taskPriorCopy = Join-Path $taskDirectory 'prior-selected-pointer.json'
        foreach ($taskPriorFile in @($taskPointerPath,$taskPriorCopy)) {
            if ((Get-Item -LiteralPath $taskPriorFile).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint) -or
                (Get-FileHash -LiteralPath $taskPriorFile -Algorithm SHA256).Hash.ToLowerInvariant() -ne $taskState.original_pointer_sha256) {
                throw 'The previously selected pointer changed'
            }
        }
        $taskPrior = Get-Content -LiteralPath $taskPointerPath -Raw | ConvertFrom-Json
        if ($taskPrior.new_base -ne $taskState.original_base -or
            $taskPrior.new_base_sha256 -ne $taskState.original_base_sha256 -or
            $taskPrior.virtual_bytes -ne $taskState.virtual_bytes -or
            $taskPrior.logical_compare_passed -ne $true -or $taskPrior.archive_verified -ne $true) {
            throw 'Prior pointer does not identify the verified original backing'
        }
    } elseif (Test-Path -LiteralPath $taskPointerPath) { throw 'A pointer appeared during initial activation' }
}

function Save-TaskCheckpointState {
    $taskState | Add-Member -NotePropertyName updated_at -NotePropertyValue ([datetime]::UtcNow.ToString('o')) -Force
    $taskNewState = $taskStatePath+'.new'
    [IO.File]::WriteAllText($taskNewState,($taskState | ConvertTo-Json -Depth 20),[Text.UTF8Encoding]::new($false))
    # PowerShell converts a null string argument to an empty path here. Use a
    # unique, nonempty backup path, preserving each earlier checkpoint state.
    $taskStateBackup = $taskStatePath+'.before-'+[guid]::NewGuid().ToString('N')
    [IO.File]::Replace($taskNewState,$taskStatePath,$taskStateBackup)
}

Assert-TaskRootUnowned
Assert-TaskPriorPointer
$taskHashChecks = @(
    @{path=$taskSource; expected=$taskState.original_overlay_sha256},
    @{path=$taskState.archived_overlay; expected=$taskState.archived_overlay_sha256},
    @{path=$taskState.original_base; expected=$taskState.original_base_sha256},
    @{path=$taskState.new_base; expected=$taskState.new_base_sha256}
)
if (-not $taskHasPriorPointer) {
    $taskHashChecks += @{path=$taskState.original_cloud_backing; expected=$taskState.original_cloud_sha256}
}
if ($ResumeMetadataCommit) {
    # This recovery mode is only for the observed first state-commit failure
    # AFTER the complete five-file hash loop. No disk had been changed. The
    # saved pending commit and unchanged metadata must still identify exactly
    # those files, and actual QEMU ownership is checked again above and below.
    $taskPendingPath = $taskStatePath+'.new'
    $taskPendingFile = Get-Item -LiteralPath $taskPendingPath
    $taskPending = Get-Content -LiteralPath $taskPendingPath -Raw | ConvertFrom-Json
    if ($taskPending.stage -ne 'activation-approved-originals-retained' -or
        $taskPending.original_overlay_removed -ne $false -or
        ([datetime]::UtcNow - $taskPendingFile.LastWriteTimeUtc).TotalMinutes -gt 10) {
        throw 'No fresh completed hash preflight exists for metadata recovery'
    }
    foreach ($taskField in @('directory','original_overlay','original_base','original_cloud_backing',
                             'archived_overlay','new_base','original_overlay_sha256','original_base_sha256',
                             'original_cloud_sha256','archived_overlay_sha256','new_base_sha256')) {
        if ($taskPending.$taskField -cne $taskState.$taskField) { throw 'Pending commit differs from verified checkpoint' }
    }
    foreach ($taskHashCheck in $taskHashChecks) {
        $taskUnchanged = Get-Item -LiteralPath $taskHashCheck.path
        if ($taskUnchanged.LastWriteTimeUtc -gt $taskPendingFile.LastWriteTimeUtc -or
            $taskUnchanged.Attributes.HasFlag([IO.FileAttributes]::ReparsePoint) -or $taskUnchanged.Length -le 0) {
            throw 'A file changed after the completed activation hash checks'
        }
    }
    Write-Output 'Reusing completed five-file hashes after the metadata-only failure; unchanged files revalidated.'
} else {
foreach ($taskHashCheck in $taskHashChecks) {
    if ($taskHashCheck.expected -notmatch '^[0-9a-f]{64}$' -or
        (Get-Item -LiteralPath $taskHashCheck.path).Attributes.HasFlag([IO.FileAttributes]::ReparsePoint) -or
        (Get-FileHash -LiteralPath $taskHashCheck.path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $taskHashCheck.expected) {
        throw 'A verified root checkpoint file changed before activation'
    }
    Write-Output ('Verified before activation: '+[IO.Path]::GetFileName($taskHashCheck.path))
}
}
Assert-TaskRootUnowned
Assert-TaskPriorPointer
# Resolve and verify the exact absolute cache target immediately before deletion.
$taskResolvedSource = (Resolve-Path -LiteralPath $taskSource).Path
if ($taskResolvedSource -ne $taskSource -or
    [IO.Path]::GetDirectoryName($taskResolvedSource) -ne $taskCache -or
    [IO.Path]::GetFileName($taskResolvedSource) -ne 'root-write-overlay.qcow2' -or
    (Get-Item -LiteralPath $taskResolvedSource).PSIsContainer) { throw 'Refusing deletion outside the exact task overlay' }
$taskState.stage = 'activation-approved-originals-retained'
Save-TaskCheckpointState
Remove-Item -LiteralPath $taskResolvedSource -ErrorAction Stop
if (Test-Path -LiteralPath $taskSource) { throw 'The old task overlay was not removed' }
$taskState.original_overlay_removed = $true
$taskState.stage = 'old-overlay-removed'
Save-TaskCheckpointState

$taskPointer = [ordered]@{schema=1; virtual_bytes=150323855360; new_base=$taskState.new_base;
    new_base_sha256=$taskState.new_base_sha256; logical_compare_passed=$true; archive_verified=$true;
    original_overlay_removed=$true; archived_overlay=$taskState.archived_overlay;
    archived_overlay_sha256=$taskState.archived_overlay_sha256; original_base=$taskState.original_base;
    original_cloud_backing=$taskState.original_cloud_backing}
$taskNewPointer = $taskPointerPath+'.new'
[IO.File]::WriteAllText($taskNewPointer,($taskPointer | ConvertTo-Json -Depth 8),[Text.UTF8Encoding]::new($false))
Assert-TaskPriorPointer
if ($taskHasPriorPointer) {
    # ReplaceFile's backup must stay on the same volume as the C: pointer.
    # A durable, hash-checked prior copy already exists in the H: checkpoint.
    $taskReplacedPointer = $taskPointerPath+'.before-'+[guid]::NewGuid().ToString('N')
    if (Test-Path -LiteralPath $taskReplacedPointer) { throw 'Prior pointer backup already exists' }
    [IO.File]::Replace($taskNewPointer,$taskPointerPath,$taskReplacedPointer)
    if ((Get-FileHash -LiteralPath $taskReplacedPointer -Algorithm SHA256).Hash.ToLowerInvariant() -ne $taskState.original_pointer_sha256) {
        throw 'Replaced pointer backup differs from the verified original'
    }
} else {
    Move-Item -LiteralPath $taskNewPointer -Destination $taskPointerPath -ErrorAction Stop
}
& $taskImageTool create -f qcow2 -F qcow2 -b $taskState.new_base $taskSource
if ($LASTEXITCODE) { throw 'The new task-root write overlay could not be created' }
& $taskImageTool check -q -f qcow2 $taskSource
if ($LASTEXITCODE) { throw 'The new task-root overlay metadata check failed' }
& $taskImageTool compare -f qcow2 -F qcow2 $taskSource $taskState.new_base
if ($LASTEXITCODE) { throw 'The fresh task-root chain differs from the verified checkpoint' }
$taskState.stage = 'new-overlay-verified-not-exported'
$taskState | Add-Member -NotePropertyName new_overlay_verified -NotePropertyValue $true -Force
Save-TaskCheckpointState
Write-Output 'Checkpoint selected and fresh overlay verified. Root NBD is still stopped; export/remount are separate steps.'
