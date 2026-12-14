# Wait for a CH552 in programming (bootloader) mode, then flash firmware
# and/or set the keys. Windows. Start it with flash-windows.bat.
# Same behaviour as flash.sh; see INSTALLATION.md.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$wchisp = Join-Path $here 'wchisp\windows-x64\wchisp.exe'
if (-not (Test-Path $wchisp)) {
  Write-Host "Cannot find $wchisp. Extract the whole zip before running this."
  exit 1
}

# --- key names -> codes (same codes as Keyboard_press in the firmware) ----
$KEYMAP_ADDR = 0x10; $KEYMAP_MAGIC = 0x4B; $KEYMAP_LEN = 12; $KEYMAP_MAX = 4
$named = @{
  ctrl = 0x80; lctrl = 0x80; control = 0x80; shift = 0x81; lshift = 0x81
  alt = 0x82; lalt = 0x82; option = 0x82
  gui = 0x83; lgui = 0x83; win = 0x83; cmd = 0x83; command = 0x83; super = 0x83; meta = 0x83
  rctrl = 0x84; rshift = 0x85; ralt = 0x86; altgr = 0x86; rgui = 0x87; rwin = 0x87; rcmd = 0x87
  up = 0xDA; down = 0xD9; left = 0xD8; right = 0xD7
  backspace = 0xB2; tab = 0xB3; enter = 0xB0; 'return' = 0xB0; esc = 0xB1; escape = 0xB1
  insert = 0xD1; ins = 0xD1; delete = 0xD4; del = 0xD4; pageup = 0xD3; pgup = 0xD3
  pagedown = 0xD6; pgdn = 0xD6; home = 0xD2; 'end' = 0xD5; capslock = 0xC1
  space = 0x20; plus = 0x2B
}
for ($i = 1; $i -le 12; $i++) { $named["f$i"] = 0xC1 + $i }        # F1 0xC2 .. F12 0xCD
for ($i = 13; $i -le 24; $i++) { $named["f$i"] = 0xF0 + $i - 13 }  # F13 0xF0 .. F24 0xFB

function Show-KeyHelp {
  Write-Host 'Keys for one switch: one key, or up to 4 joined with "+" (modifiers first).'
  Write-Host '  letters, digits, symbols   a  z  1  /  ;  ...  (uppercase adds Shift)'
  Write-Host '  modifiers                  ctrl shift alt gui(win/cmd)  rctrl rshift ralt rgui'
  Write-Host '  special                    space enter esc tab backspace delete insert'
  Write-Host '                             home end pageup pagedown up down left right'
  Write-Host '                             capslock f1 ... f24  plus (the + key)'
  Write-Host 'Examples: z    x    ctrl+z    shift+tab    space'
}

# Returns an array of key codes, or $null after printing why not.
function Convert-Keys([string]$spec) {
  if ([string]::IsNullOrEmpty($spec)) { Write-Host 'No key given.'; return $null }
  if ($spec.StartsWith('+') -or $spec.EndsWith('+') -or $spec.Contains('++')) {
    Write-Host "Bad key combo `"$spec`" (use `"plus`" for the + key)."; return $null
  }
  $codes = @()
  foreach ($tok in $spec.Split('+')) {
    if ($tok.Length -eq 1 -and [int][char]$tok -ge 0x21 -and [int][char]$tok -le 0x7E) {
      $codes += [int][char]$tok
    } elseif ($named.ContainsKey($tok.ToLower())) {
      $codes += $named[$tok.ToLower()]
    } else {
      Write-Host "Unknown key `"$tok`"."; Show-KeyHelp; return $null
    }
  }
  if ($codes.Count -gt $KEYMAP_MAX) { Write-Host "`"$spec`": at most $KEYMAP_MAX keys per switch."; return $null }
  return ,$codes
}

# --- choices -----------------------------------------------------------------
Write-Host 'Which firmware?'
Write-Host '  1) Keys only, no LEDs (osu_macropad.bin)'
Write-Host '  2) Keys + RGB LED menu (osu_macropad_rgb.bin)'
Write-Host '  3) Keep the installed firmware (only change the keys)'
$bin = $null
switch (Read-Host 'Enter 1, 2 or 3') {
  '1' { $bin = Join-Path $here 'osu_macropad.bin' }
  '2' { $bin = Join-Path $here 'osu_macropad_rgb.bin' }
  '3' { }
  default { Write-Host 'Cancelled.'; exit 1 }
}

Write-Host ''
Write-Host 'Keys (needs firmware v1.2.0 or newer):'
Write-Host '  Enter) leave the keys as they are'
Write-Host '  c)     set custom keys'
Write-Host '  d)     back to the defaults (z / x)'
$keysAction = $null; $sw1Spec = ''; $sw2Spec = ''; $sw1 = $null; $sw2 = $null
switch ((Read-Host 'Choice').ToLower()) {
  '' { }
  'c' {
    Show-KeyHelp
    do { $sw1Spec = Read-Host 'Switch 1 keys'; $sw1 = Convert-Keys $sw1Spec } while ($null -eq $sw1)
    do { $sw2Spec = Read-Host 'Switch 2 keys'; $sw2 = Convert-Keys $sw2Spec } while ($null -eq $sw2)
    $keysAction = 'custom'
  }
  'd' { $keysAction = 'default' }
  default { Write-Host 'Cancelled.'; exit 1 }
}
if ($null -eq $bin -and $null -eq $keysAction) { Write-Host 'Nothing to do.'; exit 0 }

# --- DataFlash key record ------------------------------------------------
$tmp = Join-Path ([IO.Path]::GetTempPath()) ("ch552-" + [guid]::NewGuid())
New-Item -ItemType Directory $tmp | Out-Null

function Invoke-Wchisp {
  & $wchisp @args
  if ($LASTEXITCODE -ne 0) { throw "wchisp $($args[0]) failed" }
}

function Write-Keys {
  $old = Join-Path $tmp 'old.bin'; $new = Join-Path $tmp 'new.bin'; $check = Join-Path $tmp 'check.bin'
  Invoke-Wchisp eeprom dump $old | Out-Null
  $data = [IO.File]::ReadAllBytes($old)
  if ($data.Length -ne 128) { throw 'Unexpected DataFlash size.' }
  if ($keysAction -eq 'default') {
    for ($i = 0; $i -lt $KEYMAP_LEN; $i++) { $data[$KEYMAP_ADDR + $i] = 0xFF }
  } else {
    $rec = New-Object byte[] $KEYMAP_LEN
    $rec[0] = $KEYMAP_MAGIC; $rec[1] = $sw1.Count; $rec[2] = $sw2.Count
    for ($i = 0; $i -lt $sw1.Count; $i++) { $rec[3 + $i] = $sw1[$i] }
    for ($i = 0; $i -lt $sw2.Count; $i++) { $rec[7 + $i] = $sw2[$i] }
    $sum = 0; for ($i = 0; $i -lt 11; $i++) { $sum = ($sum + $rec[$i]) -band 0xFF }
    $rec[11] = (-bnot $sum) -band 0xFF
    [Array]::Copy($rec, 0, $data, $KEYMAP_ADDR, $KEYMAP_LEN)
  }
  [IO.File]::WriteAllBytes($new, $data)
  Invoke-Wchisp eeprom write $new | Out-Null
  Invoke-Wchisp eeprom dump $check | Out-Null
  $back = [IO.File]::ReadAllBytes($check)
  if (Compare-Object $data $back) { throw 'Key record verify failed.' }
  if ($keysAction -eq 'custom') { Write-Host "Keys stored: switch 1 = $sw1Spec, switch 2 = $sw2Spec" }
  else { Write-Host 'Stored keys removed: the firmware''s own keys (z / x) apply.' }
}

# Detect the bootloader WITHOUT talking to it ("wchisp probe" sends a
# command at once, which can hang a bootloader that is still starting).
function Test-Bootloader {
  [bool](Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue |
    Where-Object { $_.InstanceId -match 'VID_(4348|1A86)&PID_55E0' })
}

# --- wait for the bootloader, then flash ---------------------------------
Write-Host ''
if ($bin) { Write-Host "Firmware: $bin" }
if ($keysAction -eq 'custom') { Write-Host "Keys: switch 1 = $sw1Spec, switch 2 = $sw2Spec" }
if ($keysAction -eq 'default') { Write-Host "Keys: back to the firmware's defaults" }
Write-Host 'Now put the pad into programming mode: hold switch 1 while plugging it in'
Write-Host '(firmware v1.2.0+), or use the resistor (see INSTALLATION.md).'
Write-Host 'Waiting for the CH552 bootloader... (close this window to cancel)'

try {
  for ($attempt = 1; $attempt -le 3; $attempt++) {
    while (-not (Test-Bootloader)) { Start-Sleep -Milliseconds 300 }
    Write-Host 'Bootloader found, working...'
    Start-Sleep -Seconds 1  # let it finish enumerating before the first command
    try {
      # Keys first: flashing ends with a reset, which ends the session.
      if ($keysAction) { Write-Keys }
      if ($bin) { Invoke-Wchisp flash $bin }
      Write-Host ''
      Write-Host 'Done! Unplug the pad and plug it back in normally.'
      exit 0
    } catch {
      Write-Host ''
      Write-Host "That failed: $_"
      if ($attempt -lt 3) {
        Write-Host "Unplug the pad and enter programming mode again; retrying (attempt $($attempt + 1) of 3)..."
        while (Test-Bootloader) { Start-Sleep -Milliseconds 300 }
      }
    }
  }
  Write-Host 'Failed 3 times. See the troubleshooting section of INSTALLATION.md.'
  exit 1
} finally {
  Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
