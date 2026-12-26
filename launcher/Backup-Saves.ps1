# Read the saves before launch, but only archive them once the game has started.
function Read-SaveSnapshots([string]$SaveRoot, [string]$FileName) {
    foreach ($folder in @(Get-ChildItem -LiteralPath $SaveRoot -Directory -ErrorAction SilentlyContinue)) {
        $file = Get-ChildItem -LiteralPath $folder.FullName -File -Force -ErrorAction SilentlyContinue | Where-Object { $_.Name -eq $FileName }
        if (-not $file) { continue }
        try {
            [pscustomobject]@{ Folder = $folder.FullName; Name = $file.Name; Written = $file.LastWriteTime; Bytes = [IO.File]::ReadAllBytes($file.FullName) }
        }
        catch { Write-Host "Save backup skipped: $($_.Exception.Message)" }
    }
}

function Backup-Saves([object[]]$Snapshots, [string]$Extension, [int]$Keep = 10) {
    Add-Type -AssemblyName System.IO.Compression
    $culture = [Globalization.CultureInfo]::InvariantCulture
    $format = 'dd_MM_yyyy--HH_mm'
    $suffix = $Extension.ToLowerInvariant()
    foreach ($snapshot in $Snapshots) {
        try {
            $directory = Join-Path $snapshot.Folder 'Q-backup'
            [void][IO.Directory]::CreateDirectory($directory)
            $base = Join-Path $directory ([DateTime]::Now.ToString($format, $culture) + "--$suffix")
            $target = "$base.zip"
            for ($number = 2; Test-Path -LiteralPath $target; $number++) { $target = "$base ($number).zip" }
            $partial = "$target.tmp"
            try {
                $zip = New-Object IO.Compression.ZipArchive([IO.File]::Create($partial), [IO.Compression.ZipArchiveMode]::Create)
                try {
                    # Saves are encrypted, so compression would not shrink them.
                    $entry = $zip.CreateEntry($snapshot.Name, [IO.Compression.CompressionLevel]::NoCompression)
                    $entry.LastWriteTime = $snapshot.Written
                    $stream = $entry.Open()
                    try { $stream.Write($snapshot.Bytes, 0, $snapshot.Bytes.Length) } finally { $stream.Dispose() }
                }
                finally { $zip.Dispose() }
                [IO.File]::Move($partial, $target)
            }
            finally { [IO.File]::Delete($partial) }
            Write-Host "Save backup: $target"

            # The day-first names do not sort by age, so parse them.
            Get-ChildItem -LiteralPath $directory -File |
                Where-Object { $_.Name -match "^\d\d_\d\d_\d{4}--\d\d_\d\d--$suffix( \(\d+\))?\.zip$" } |
                Sort-Object { [DateTime]::ParseExact($_.Name.Substring(0, 17), $format, $culture) }, { if ($_.Name -match '\((\d+)\)') { [int]$Matches[1] } else { 1 } } -Descending |
                Select-Object -Skip $Keep |
                Remove-Item -Force
        }
        catch { Write-Host "Save backup failed: $($_.Exception.Message)" }
    }
}
