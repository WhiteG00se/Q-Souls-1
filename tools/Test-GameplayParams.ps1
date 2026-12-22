#Requires -PSEdition Desktop
param([string]$GamePath = 'D:\Games\Steam\steamapps\common\DARK SOULS REMASTERED')
$ErrorActionPreference = 'Stop'
$launcher = Join-Path (Split-Path -Parent $PSScriptRoot) 'launcher'
Add-Type -Path @((Join-Path $launcher 'StartingClasses.cs'), (Join-Path $launcher 'GameplayParams.cs'))
$original = [IO.File]::ReadAllBytes((Join-Path $GamePath 'param\GameParam\GameParam.parambnd.dcx'))
$before = [StartingClasses]::Unpack($original)
$after = [StartingClasses]::Unpack([GameplayParams]::Patch($original))
function Assert([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }

# Read tables independently of the patcher, returning copied rows and their names by ID.
function Read-Param([byte[]]$Data, [string]$Name, [int]$RowSize) {
    for ($i = 0; $i -lt [BitConverter]::ToInt32($Data, 16); $i++) {
        $entry = 32 + 24 * $i
        $text = [BitConverter]::ToInt32($Data, $entry + 16)
        $end = [Array]::IndexOf($Data, [byte]0, $text)
        if (-not [Text.Encoding]::ASCII.GetString($Data, $text, $end - $text).EndsWith("\$Name.param")) { continue }
        $start = [BitConverter]::ToInt32($Data, $entry + 8)
        $size = [BitConverter]::ToInt32($Data, $entry + 4)
        $rows = [ordered]@{}
        for ($j = 0; $j -lt [BitConverter]::ToUInt16($Data, $start + 10); $j++) {
            $row = $start + 48 + 12 * $j
            $bytes = New-Object byte[] $RowSize
            [Array]::Copy($Data, $start + [BitConverter]::ToInt32($Data, $row + 4), $bytes, 0, $RowSize)
            $label = $start + [BitConverter]::ToInt32($Data, $row + 8)
            Assert ($label -lt $start + $size) "$Name name is out of bounds."
            $labelEnd = [Array]::IndexOf($Data, [byte]0, $label)
            $rows.Add([string][BitConverter]::ToInt32($Data, $row), @{
                Bytes = $bytes; Name = [BitConverter]::ToString($Data, $label, $labelEnd - $label)
            })
        }
        return $rows
    }
    throw "Missing $Name."
}
function Get-Changes([byte[]]$Old, [byte[]]$New) {
    for ($i = 0; $i -lt $Old.Length; $i++) { if ($Old[$i] -ne $New[$i]) { $i } }
}
function Assert-Only($Old, $New, [int[]]$Allowed, [string]$Message) {
    Assert ($Old.Name -ceq $New.Name) "$Message name changed."
    foreach ($index in Get-Changes $Old.Bytes $New.Bytes) { Assert ($Allowed -contains $index) "$Message byte $index changed." }
}

$oldBullets = Read-Param $before Bullet 160; $newBullets = Read-Param $after Bullet 160
$oldMagic = Read-Param $before Magic 48; $newMagic = Read-Param $after Magic 48
$oldEffects = Read-Param $before SpEffectParam 368; $newEffects = Read-Param $after SpEffectParam 368
$oldWeapons = Read-Param $before EquipParamWeapon 272; $newWeapons = Read-Param $after EquipParamWeapon 272

$heals = @(@(5000,1400,3110), @(5010,1420,3120), @(5020,1410,3130))
$added = @{}; $healEffects = @()
foreach ($heal in $heals) {
    $magic = $newMagic["$($heal[0])"].Bytes
    Assert ([BitConverter]::ToInt16($magic, 10) -eq $heal[2] -and $magic[35] -eq 1) "Miracle $($heal[0]) does not use its bullet."
    foreach ($level in 0..4) {
        $added["$($heal[2] + $level)"] = $heal[1] + $level
        $healEffects += "$($heal[1] + $level)"
    }
}
foreach ($id in $added.Keys) {
    $row = $newBullets[$id].Bytes
    Assert-Only $oldBullets['3100'] $newBullets[$id] (@(72..75) + @(96..99) + @(108..111)) "Bullet $id"
    Assert ([BitConverter]::ToSingle($row, 72) -eq 40) "Bullet $id range is wrong."
    # The caster and allies receive the same effect.
    Assert ([BitConverter]::ToInt32($row, 96) -eq $added[$id] -and [BitConverter]::ToInt32($row, 108) -eq $added[$id]) "Bullet $id effect is wrong."
}
$kept = @($newBullets.Keys | Where-Object { -not $added.ContainsKey($_) })
Assert (($kept -join ',') -eq (@($oldBullets.Keys) -join ',')) 'Existing bullet order changed.'
$sunlight = @(3100..3104) + @(3200..3204)
foreach ($id in $oldBullets.Keys) {
    $allowed = if ($sunlight -contains [int]$id) { 72..75 } else { @() }
    Assert-Only $oldBullets[$id] $newBullets[$id] $allowed "Bullet $id"
}
foreach ($id in $sunlight) { Assert ([BitConverter]::ToSingle($newBullets["$id"].Bytes, 72) -eq 60) "Bullet $id range is wrong." }
foreach ($id in $oldMagic.Keys) {
    $allowed = if (@('5000','5010','5020') -contains $id) { @(10,11,35) } else { @() }
    Assert-Only $oldMagic[$id] $newMagic[$id] $allowed "Magic $id"
}
foreach ($id in $healEffects) {
    # Same target flags as Soothing Sunlight: caster and allies, never enemies.
    Assert ($newEffects[$id].Bytes[349] -eq $oldEffects['1430'].Bytes[349]) "Effect $id has wrong targets."
    Assert-Only $oldEffects[$id] $newEffects[$id] @(349) "Effect $id"
}
$oldUpgrades = Read-Param $before ReinforceParamWeapon 88; $newUpgrades = Read-Param $after ReinforceParamWeapon 88
# Physical block, stability at +0 and at maximum upgrade.
$classes = @{ 1 = @(70,40,44); 2 = @(85,50,55); 3 = @(88,60,66); 4 = @(91,70,77) }
# One known item per equipment type.
$known = @{ 1300000=1; 1360000=1; 100000=2; 200000=2; 400000=2; 500000=2; 700000=2; 1600000=2; 1403000=2; 300000=3; 351000=4
    600000=3; 800000=3; 1000000=3; 1100000=3; 1450000=3; 1501000=4; 1507000=4; 750000=4; 850000=4 }
$checked = 0; $types = @{}
$blocking = 0
foreach ($id in $oldWeapons.Keys) {
    $old = $oldWeapons[$id].Bytes; $new = $newWeapons[$id].Bytes
    if ([BitConverter]::ToSingle($old, 48) -eq 0) { Assert-Only $oldWeapons[$id] $newWeapons[$id] @() "Weapon $id"; continue }
    Assert-Only $oldWeapons[$id] $newWeapons[$id] @(48,49,50,51,212,213) "Weapon $id"
    $physical = [BitConverter]::ToSingle($new, 48); $stability = [BitConverter]::ToInt16($new, 212)
    $class = $classes.Keys | Where-Object { $classes[$_][0] -eq $physical -and $classes[$_][1] -eq $stability }
    Assert ($null -ne $class) "Weapon $id has no valid block class."
    if ($known.ContainsKey([int]$id)) { Assert ($known[[int]$id] -eq $class) "Weapon $id is in class $class."; $checked++ }
    $types[[int][BitConverter]::ToInt16($new, 214)] = $true
    $blocking++
}

Assert ($checked -eq $known.Count) "Only $checked of $($known.Count) known items were found."
$upgraded = @{}
foreach ($type in $types.Keys) {
    $previous = 0
    for ($level = 0; $newUpgrades.Contains("$($type + $level)"); $level++) {
        $rate = [BitConverter]::ToSingle($newUpgrades["$($type + $level)"].Bytes, 76)
        Assert ($rate -ge 1 -and $rate -gt $previous) "Upgrade $($type + $level) does not raise stability."
        $previous = $rate; $upgraded["$($type + $level)"] = $true
    }
    foreach ($class in $classes.Values) {
        Assert ([Math]::Floor($class[1] * $previous) -eq $class[2]) "Upgrade path $type does not reach $($class[2])."
    }
}
foreach ($id in $oldUpgrades.Keys) {
    $allowed = if ($upgraded.ContainsKey($id)) { 76..79 } else { @() }
    Assert-Only $oldUpgrades[$id] $newUpgrades[$id] $allowed "Upgrade $id"
}

# Outside the five edited tables and the moved bullet table's binder entry, nothing may change.
$ranges = @()
for ($i = 0; $i -lt [BitConverter]::ToInt32($before, 16); $i++) {
    $entry = 32 + 24 * $i
    $text = [BitConverter]::ToInt32($before, $entry + 16)
    $name = [Text.Encoding]::ASCII.GetString($before, $text, [Array]::IndexOf($before, [byte]0, $text) - $text)
    if ($name -match '\\Bullet\.param$') { $ranges += ,@(($entry + 4), ($entry + 24)) }
    if ($name -match '\\(Magic|SpEffectParam|EquipParamWeapon|ReinforceParamWeapon)\.param$') {
        $start = [BitConverter]::ToInt32($before, $entry + 8)
        $ranges += ,@($start, ($start + [BitConverter]::ToInt32($before, $entry + 4)))
    }
}
foreach ($index in Get-Changes $before $after) {
    Assert (@($ranges | Where-Object { $index -ge $_[0] -and $index -lt $_[1] }).Count -eq 1) "Unrelated byte $index changed."
}
$rejected = $false
try { [void][GameplayParams]::Patch([GameplayParams]::Patch($original)) } catch { $rejected = $true }
Assert $rejected 'An already patched archive was accepted.'
Write-Output "PASS: 15 ally heals at 40 m, Sunlight at 60 m, $blocking weapon rows in four block classes, $($types.Count) upgrade paths, unrelated data preserved."
