#Requires -PSEdition Desktop
$ErrorActionPreference = 'Stop'
$repository = Split-Path -Parent $PSScriptRoot
. (Join-Path $repository 'launcher\Backup-Saves.ps1')
function Assert($ok, $message) { if (-not $ok) { throw $message } }
$root = Join-Path 'D:\AI\Temp\Q-Souls-1\save-backup-tests' ([Guid]::NewGuid().ToString('N'))
$account = Join-Path $root 'account'
$backups = Join-Path $account 'Q-backup'
New-Item -ItemType Directory -Path $backups, (Join-Path $root 'empty') -Force | Out-Null
$save = Join-Path $account 'SAVE0000.sl2'
$bytes = New-Object byte[] 100000
(New-Object Random 1).NextBytes($bytes)
[IO.File]::WriteAllBytes($save, $bytes)
[IO.File]::WriteAllText((Join-Path $account 'SAVE0000.co2'), 'other ending')

# Ten existing backups; the oldest has the highest day number, then two share a minute.
$old = @('31_12_2025--12_00--sl2.zip', '01_01_2026--12_00--sl2.zip', '01_01_2026--12_00--sl2 (2).zip') + @(2..8 | ForEach-Object { "0${_}_01_2026--12_00--sl2.zip" })
$other = @(1..12 | ForEach-Object { '{0:00}_01_2025--12_00--co2.zip' -f $_ }) + 'my own.zip'
foreach ($name in $old + $other) { [IO.File]::WriteAllText((Join-Path $backups $name), 'fixture') }

$snapshots = @(Read-SaveSnapshots $root 'SAVE0000.SL2')
Assert ($snapshots.Count -eq 1) 'Wrong saves selected.'
[IO.File]::WriteAllText($save, 'changed by the running game')
Backup-Saves $snapshots 'SL2'

$names = @(Get-ChildItem -LiteralPath $backups -File | ForEach-Object Name)
$new = @($names | Where-Object { $_ -notin $old + $other })
Assert ($new.Count -eq 1 -and $new[0] -cmatch '^\d\d_\d\d_\d{4}--\d\d_\d\d--sl2\.zip$') 'Backup name differs.'
Assert (@($names | Where-Object { $_ -like '*--sl2*.zip' }).Count -eq 10) 'Rotation did not keep 10 backups.'
Assert ($old[0] -notin $names -and $old[1] -in $names) 'Rotation did not remove the oldest backup.'
Assert (-not ($other | Where-Object { $_ -notin $names })) 'Rotation touched other files.'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead((Join-Path $backups $new[0]))
try {
    Assert ($zip.Entries.Count -eq 1 -and $zip.Entries[0].FullName -ceq 'SAVE0000.sl2') 'Archived save name differs.'
    $copy = New-Object IO.MemoryStream
    $stream = $zip.Entries[0].Open(); $stream.CopyTo($copy); $stream.Dispose()
    Assert ([Convert]::ToBase64String($copy.ToArray()) -ceq [Convert]::ToBase64String($bytes)) 'Archived save differs from the pre-launch save.'
} finally { $zip.Dispose() }
Assert (@(Read-SaveSnapshots (Join-Path $root 'missing') 'SAVE0000.sl2').Count -eq 0) 'Missing save folder not handled.'
Backup-Saves @() 'sl2'

# Retry when the minute changes between two backups.
do {
    Get-ChildItem -LiteralPath $backups -File | Remove-Item
    $minute = [DateTime]::Now.ToString('dd_MM_yyyy--HH_mm', [Globalization.CultureInfo]::InvariantCulture)
    1..3 | ForEach-Object { Backup-Saves $snapshots 'sl2' -Keep 2 }
} while ($minute -ne [DateTime]::Now.ToString('dd_MM_yyyy--HH_mm', [Globalization.CultureInfo]::InvariantCulture))
$names = @(Get-ChildItem -LiteralPath $backups -File | ForEach-Object Name | Sort-Object)
Assert (($names -join '|') -ceq "$minute--sl2 (2).zip|$minute--sl2 (3).zip") 'Same-minute numbering or rotation differs.'
Write-Output 'PASS: selected ending only, pre-launch content, archive naming, 10-backup rotation by date, same-minute numbering, other files untouched, missing saves. Fixture files only; no game launched.'
