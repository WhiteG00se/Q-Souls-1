#Requires -PSEdition Desktop
$ErrorActionPreference = 'Stop'
$repository = Split-Path -Parent $PSScriptRoot
$temporary = Join-Path 'D:\AI\Temp\Q-Souls-1\save-options-tests' ([Guid]::NewGuid().ToString('N'))
$package = Join-Path $temporary 'SeamlessCoop_here\SeamlessCoop'
New-Item -ItemType Directory -Path (Join-Path $package 'locale') -Force | Out-Null
Add-Type -AssemblyName System.Windows.Forms
[void][Reflection.Assembly]::LoadFrom((Join-Path $repository '_launch-Q-Souls-1.exe'))
$iniPath = Join-Path $package 'ds1sc_settings.ini'
[IO.File]::WriteAllText($iniPath, "[PASSWORD]`r`ncooppassword = test-party`r`n[SAVE]`r`nsave_file_extension = co2`r`n[GAMEPLAY]`r`nallow_invaders = 0`r`n")
[IO.File]::WriteAllText((Join-Path $package 'ds1sc.dll'), 'fixture, never loaded')
[IO.File]::WriteAllText((Join-Path $package 'locale\english.json'), '{}')
$flags = [Reflection.BindingFlags]'Instance,NonPublic'
function Assert($ok, $message) { if (-not $ok) { throw $message } }
function Field($form, $name) { return $form.GetType().GetField($name, $flags).GetValue($form) }
function Wait-Save($form, $failure = $false) {
    $method = $form.GetType().GetMethod('SettingsSaving', $flags)
    $limit = [DateTime]::UtcNow.AddSeconds(10)
    do { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 10; $pending = $method.Invoke($form, @()) } while ($pending -and [DateTime]::UtcNow -lt $limit)
    Assert (-not $pending -and (Field $form 'saveFailed') -eq $failure) 'Save did not finish as expected.'
}
function Show-Fixture($form) {
    $form.Opacity = 0; $form.ShowInTaskbar = $false; $form.StartPosition = [Windows.Forms.FormStartPosition]::Manual
    $form.Location = New-Object Drawing.Point(-32000, -32000); $form.Show(); [Windows.Forms.Application]::DoEvents()
}
function Extension { return [LauncherFiles]::ReadValue([IO.File]::ReadAllText($iniPath), 'SAVE', 'save_file_extension', '') }
$form = New-Object LauncherWindow($temporary, $false)
try {
    Show-Fixture $form; Wait-Save $form
    $helper = Field $form 'controllerHelper'
    Assert (-not $helper.Checked -and $helper.Text -eq 'Controller detection helper') 'Helper default or label differs.'
    Assert ($helper.Parent.GetRow($helper) -eq 0) 'Helper is not above Savegame.'
    $eldenRing = Field $form 'eldenRingInputs'
    Assert ($eldenRing.Checked -and $eldenRing.Text -ceq 'Elden Ring Inputs') 'Elden Ring Inputs default or label differs.'
    $eldenRing.Checked = $false
    $helper.Checked = $true; $helper.Checked = $false; $helper.Checked = $true
    Wait-Save $form
    [xml]$saved = Get-Content (Join-Path $temporary '.local\launcher.xml') -Raw
    Assert ($saved.LauncherSettings.ControllerHelper -eq 'true') 'Latest helper edit was not saved.'
    Assert ($saved.LauncherSettings.EldenRingInputs -eq 'false') 'Elden Ring Inputs edit was not saved.'
    $sl2 = Field $form 'sl2'; $co2 = Field $form 'co2'; $custom = Field $form 'custom'
    $input = Field $form 'customExtension'; $group = Field $form 'customExtensionGroup'; $info = Field $form 'saveInfo'; $coop = Field $form 'seamless'
    Assert ($sl2.Checked -and (Extension) -ceq 'SL2') 'Default did not stay sl2 despite the co-op package default.'
    Assert (-not $group.Visible) 'Custom input is visible for sl2.'
    Assert ($info.Text -ceq "Vanilla, works with Steam cloud sync.`r`nOnly load modded saves in the modded game and vice versa.") 'sl2 remark differs.'
    $coop.Checked = $false; Wait-Save $form
    Assert ($sl2.Checked -and (Extension) -ceq 'SL2') 'Disabling co-op changed the save extension.'
    $coop.Checked = $true; Wait-Save $form
    Assert ($sl2.Checked) 'Enabling co-op changed the save extension.'
    $co2.Checked = $true; Wait-Save $form
    Assert ((Extension) -ceq 'CO2' -and -not $group.Visible) 'co2 selection not saved.'
    Assert ($info.Text.EndsWith("Default for Seemless Co-op. Doesn't work with Steam cloud sync.")) 'co2 remark differs.'
    $coop.Checked = $false; Wait-Save $form
    Assert ($co2.Checked -and (Extension) -ceq 'CO2') 'Co-op toggle changed co2 selection.'
    $custom.Checked = $true; Wait-Save $form $true
    Assert ($group.Visible -and -not (Field $form 'play').Enabled) 'Empty custom selection did not show input/block Play.'
    $prefix = Field $form 'customExtensionPrefix'
    Assert ($prefix -is [Windows.Forms.Label] -and $prefix.Text -eq '.' -and $prefix.Parent -eq $group -and $input.BorderStyle -eq [Windows.Forms.BorderStyle]::None) 'Custom dot is not an integrated read-only prefix.'
    Assert ($info.Text -ceq 'You better know what you are doing!') 'Custom warning missing for empty input.'
    Assert ($group.Parent -eq $custom.Parent -and $group.Left -gt $custom.Right) 'Custom input is not beside Custom.'
    $normalGap = $co2.Left - $sl2.Right
    Assert ([Math]::Abs(($group.Left - $custom.Right) - 2.5 * $normalGap) -le 1) 'Custom input gap is not 2.5 times the toggle gap.'
    Assert ([Math]::Abs(($group.Top + $group.Height / 2) - ($custom.Top + $custom.Height / 2)) -le 2) 'Custom input is not vertically centered.'
    Assert ($prefix.BackColor -eq $input.BackColor -and $prefix.ForeColor -eq $input.ForeColor -and $prefix.Width -lt 28 * $form.DeviceDpi / 96) 'Dot does not blend into the input.'
    $tenChars = [Windows.Forms.TextRenderer]::MeasureText('0000000000', $input.Font, [Drawing.Size]::Empty, [Windows.Forms.TextFormatFlags]::NoPadding).Width
    Assert ([Math]::Abs($input.ClientSize.Width - $tenChars) -le 2) 'Input is not sized for ten characters.'
    Assert ($custom.BackColor -eq (Field $form 'play').BackColor -and $custom.ForeColor -eq (Field $form 'play').ForeColor) 'Selected toggle does not match Play.'
    $input.Text = 'mySave9'; Wait-Save $form
    Assert ((Extension) -ceq 'MYSAVE9' -and (Field $form 'play').Enabled) 'Custom extension not persisted.'
    Assert ($info.Text.EndsWith("You better know what you are doing!")) 'Custom remark differs.'
    $input.Text = 'sl2'; Wait-Save $form
    Assert ($info.Text -ceq 'You better know what you are doing!') 'Custom warning changed for a known extension.'
    $input.Text = 'mySave9'; Wait-Save $form
    $input.Text = '../bad'; Wait-Save $form $true
    Assert ((Extension) -ceq 'MYSAVE9') 'Invalid custom value changed the active save setting.'
    $input.Text = 'mySave9'; Wait-Save $form
} finally { $form.Dispose() }
$form = New-Object LauncherWindow($temporary, $false)
try {
    Show-Fixture $form; Wait-Save $form
    Assert ((Field $form 'controllerHelper').Checked) 'Helper choice lost after reopening.'
    Assert (-not (Field $form 'eldenRingInputs').Checked) 'Elden Ring Inputs choice lost after reopening.'
    Assert ((Field $form 'custom').Checked -and (Field $form 'customExtension').Text -eq 'mySave9') 'Custom choice lost after reopening.'
    Assert (-not (Field $form 'seamless').Checked) 'Co-op choice was altered by save mode.'
    (Field $form 'seamless').Checked = $true; Wait-Save $form
    Assert ((Field $form 'custom').Checked -and (Extension) -ceq 'MYSAVE9') 'Enabling co-op changed custom extension.'
    (Field $form 'controllerHelper').Checked = $false
    (Field $form 'sl2').Checked = $true; Wait-Save $form
    Assert ((Extension) -ceq 'SL2' -and -not (Field $form 'customExtensionGroup').Visible) 'Returning to sl2 failed.'
} finally { $form.Dispose() }
Write-Output 'PASS: sl2 default, independent co-op toggle, sl2/co2/custom remarks, fixed dot, conditional input, autosave, invalid input blocking, and persistence across reopening. Fixture files only; no game launched.'
