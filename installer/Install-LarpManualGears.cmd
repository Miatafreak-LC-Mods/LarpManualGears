<# : LarpCity Manual Gears installer. Plain text: the first lines are a batch file that starts the PowerShell below.
@echo off
setlocal
set "LMG_SELF=%~f0"
set "LMG_A1=%~1"
set "LMG_A2=%~2"
set "LMG_A3=%~3"
powershell -NoProfile -ExecutionPolicy Bypass -Command "iex (Get-Content -Raw -LiteralPath $env:LMG_SELF)"
exit /b %ERRORLEVEL%
#>

# LarpCity Manual Gears installer
#   Double-click:                          menu
#   Install-LarpManualGears.cmd /install   "<LarpCity folder>" [/quiet]   (asks about keys, start mode and overlay; with /quiet, settings stay as they are)
#   Install-LarpManualGears.cmd /update    "<LarpCity folder>" [/quiet]   (keeps your settings)
#   Install-LarpManualGears.cmd /keys      "<LarpCity folder>"            (choose keys or controller buttons)
#   Install-LarpManualGears.cmd /uninstall "<LarpCity folder>" [/quiet]   (/quiet keeps your settings)
# It copies files into the LarpCity folder and nothing else: no downloads, no registry, no admin rights.

$ErrorActionPreference = 'Stop'
$Version = '1.0.3-beta5'
$Here    = Split-Path -Parent $env:LMG_SELF
$Files   = Join-Path $Here 'files'
$Mode    = "$env:LMG_A1".ToLower()
$Target  = "$env:LMG_A2"
$Quiet   = ("$env:LMG_A3".ToLower() -eq '/quiet') -or ("$env:LMG_A2".ToLower() -eq '/quiet')
if ($Target.ToLower() -eq '/quiet') { $Target = '' }

function Say($text, $color = 'Gray') { Write-Host $text -ForegroundColor $color }
function Finish($code) {
    if (-not $Quiet) { Write-Host ''; [void](Read-Host 'Press Enter to close') }
    exit $code
}
function Fail($text) { Say ''; Say "STOPPED: $text" 'Red'; Finish 1 }

# The LarpCity folder is the one that holds bin\larp.exe. Accepts that folder, its bin folder, or larp.exe itself.
function Resolve-Root($path) {
    $p = "$path".Trim().Trim('"')
    if (-not $p) { return $null }
    if (Test-Path -LiteralPath $p -PathType Leaf) { $p = Split-Path -Parent $p }
    if (-not (Test-Path -LiteralPath $p -PathType Container)) { return $null }
    $p = (Resolve-Path -LiteralPath $p).ProviderPath.TrimEnd('\')
    if (Test-Path -LiteralPath (Join-Path $p 'bin\larp.exe')) { return $p }
    if ((Split-Path -Leaf $p) -eq 'bin' -and (Test-Path -LiteralPath (Join-Path $p 'larp.exe'))) { return Split-Path -Parent $p }
    return $null
}

function Find-Roots {
    $found = @()
    $places = @($env:LOCALAPPDATA, $Here, (Split-Path -Parent $Here)) | Where-Object { $_ }
    foreach ($place in $places) {
        $r = Resolve-Root $place
        if ($r) { $found += $r }
        Get-ChildItem -LiteralPath $place -Directory -ErrorAction SilentlyContinue | ForEach-Object {
            $r = Resolve-Root $_.FullName
            if ($r) { $found += $r }
        }
    }
    return @($found | Select-Object -Unique)
}

function Choose-Root {
    $roots = @(Find-Roots)
    while ($true) {
        Say ''
        if ($roots.Count) {
            Say 'LarpCity folders found:' 'White'
            for ($i = 0; $i -lt $roots.Count; $i++) { Say ("  [{0}] {1}" -f ($i + 1), $roots[$i]) }
            $answer = Read-Host 'Type a number, or paste the path of another LarpCity folder (Q to quit)'
        } else {
            Say 'No LarpCity folder found automatically.' 'Yellow'
            $answer = Read-Host 'Paste the path of your LarpCity folder, the one that contains "bin" and "mods" (Q to quit)'
        }
        if ($answer -match '^\s*q\s*$') { exit 0 }
        $n = 0
        if ([int]::TryParse($answer, [ref]$n) -and $n -ge 1 -and $n -le $roots.Count) { return $roots[$n - 1] }
        $r = Resolve-Root $answer
        if ($r) { return $r }
        Say 'That is not a LarpCity folder (no bin\larp.exe in it).' 'Yellow'
    }
}

function Test-GameRunning($root) {
    $exe = Join-Path $root 'bin\larp.exe'
    foreach ($p in @(Get-Process -Name larp -ErrorAction SilentlyContinue)) {
        $path = $null
        try { $path = $p.Path } catch { }
        if (-not $path -or $path -ieq $exe) { return $true }
    }
    return $false
}

function Get-Sha256($path) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash([System.IO.File]::ReadAllBytes($path))) } finally { $sha.Dispose() }
}

function Same-File($a, $b) {
    if (-not (Test-Path -LiteralPath $b)) { return $false }
    return (Get-Sha256 $a) -eq (Get-Sha256 $b)
}

function Put($from, $to) {
    $dir = Split-Path -Parent $to
    if (-not (Test-Path -LiteralPath $dir)) { [void](New-Item -ItemType Directory -Path $dir -Force) }
    if (Same-File $from $to) { Say "  unchanged  $to" 'DarkGray'; return }
    $was = Test-Path -LiteralPath $to
    Copy-Item -LiteralPath $from -Destination $to -Force
    if (-not (Same-File $from $to)) { throw "could not write $to" }
    Say ("  {0}  {1}" -f $(if ($was) { 'updated  ' } else { 'added    ' }), $to)
}

# One setting in the ini: changes the line if the key is there, adds it if not. Everything else in the file stays.
function Set-Ini($path, $key, $value) {
    $lines = @(Get-Content -LiteralPath $path)
    $done = $false
    $out = foreach ($line in $lines) {
        if ($line -match ('^\s*' + [regex]::Escape($key) + '\s*=')) { if (-not $done) { $done = $true; "$key=$value" } } else { $line }
    }
    if (-not $done) { $out = @($out) + "$key=$value" }
    Set-Content -LiteralPath $path -Value $out -Encoding ASCII
    Say "  set        $key=$value"
}

# The value the mod would use: the last line that sets the key.
function Get-Ini($path, $key, $default) {
    $value = $default
    if (Test-Path -LiteralPath $path) {
        foreach ($line in @(Get-Content -LiteralPath $path)) {
            if ($line -match ('^\s*' + [regex]::Escape($key) + '\s*=(.*)$')) { $value = $Matches[1].Trim() }
        }
    }
    return $value
}

# Every question is answered with Y or N. There is no default: Enter alone asks again.
function YesNo($question) {
    Say ''
    while ($true) {
        $a = "$(Read-Host "$question (Y/N)")".Trim()
        if ($a -match '^(y|yes)$') { return $true }
        if ($a -match '^(n|no)$') { return $false }
        Say '  Please type Y or N.' 'Yellow'
    }
}

# ---- keys and controller buttons ------------------------------------------------------------------
# Names as the mod's ini takes them.
$KeyNames = @{
    0x21 = 'PAGEUP'; 0x22 = 'PAGEDOWN'; 0x23 = 'END'; 0x24 = 'HOME'; 0x2D = 'INSERT'; 0x2E = 'DELETE'
    0x26 = 'UP'; 0x28 = 'DOWN'; 0x25 = 'LEFT'; 0x27 = 'RIGHT'; 0x20 = 'SPACE'; 0x09 = 'TAB'; 0x0D = 'ENTER'
    0x10 = 'SHIFT'; 0x11 = 'CTRL'; 0x12 = 'ALT'; 0x14 = 'CAPSLOCK'; 0x08 = 'BACKSPACE'; 0x13 = 'PAUSE'
    0x6B = 'NUMADD'; 0x6D = 'NUMSUBTRACT'; 0x6A = 'NUMMULTIPLY'; 0x6F = 'NUMDIVIDE'; 0x6E = 'NUMDECIMAL'
    0xBC = 'COMMA'; 0xBE = 'PERIOD'; 0xBD = 'MINUS'; 0xBB = 'PLUS'; 0xDB = 'LBRACKET'; 0xDD = 'RBRACKET'
    0xDC = 'BACKSLASH'; 0xBF = 'SLASH'; 0xBA = 'SEMICOLON'; 0xDE = 'QUOTE'
}
$PadNames = @('PAD_UP', 'PAD_DOWN', 'PAD_LEFT', 'PAD_RIGHT', 'PAD_START', 'PAD_BACK', 'PAD_L3', 'PAD_R3', 'PAD_LB', 'PAD_RB', 'PAD_LT', 'PAD_RT', 'PAD_A', 'PAD_B', 'PAD_X', 'PAD_Y')
$PadBits  = @(0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080, 0x0100, 0x0200, 0, 0, 0x1000, 0x2000, 0x4000, 0x8000)

function Get-KeyName($vk) {
    if ($KeyNames.ContainsKey([int]$vk)) { return $KeyNames[[int]$vk] }
    if (($vk -ge 0x30 -and $vk -le 0x39) -or ($vk -ge 0x41 -and $vk -le 0x5A)) { return [string][char]$vk }
    if ($vk -ge 0x70 -and $vk -le 0x87) { return 'F' + ($vk - 0x6F) }
    if ($vk -ge 0x60 -and $vk -le 0x69) { return 'NUM' + ($vk - 0x60) }
    return ('0x{0:X2}' -f $vk)
}

# A typed name, checked the way the mod reads it. $null when the mod would not understand it.
function Test-KeyName($name) {
    $u = "$name".Trim().ToUpper()
    if (-not $u) { return $null }
    if ($KeyNames.Values -contains $u -or $PadNames -contains $u -or $u -eq 'NONE') { return $u }
    if ($u -match '^[A-Z0-9]$' -or $u -match '^NUM[0-9]$') { return $u }
    if ($u -match '^F([1-9]|1[0-9]|2[0-4])$') { return $u }
    if ($u -match '^0X[0-9A-F]{1,2}$' -and [Convert]::ToInt32($u.Substring(2), 16) -gt 0) { return '0x' + $u.Substring(2) }
    return $null
}

$script:InputReady = $null
function Start-Input {
    if ($null -ne $script:InputReady) { return $script:InputReady }
    try {
        Add-Type -Namespace Lmg -Name Native -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern short GetAsyncKeyState(int vk);
[System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)]
public struct PadState { public uint packet; public ushort buttons; public byte lt, rt; public short lx, ly, rx, ry; }
[System.Runtime.InteropServices.DllImport("xinput1_4.dll", EntryPoint = "XInputGetState")] static extern uint Get14(uint index, out PadState state);
[System.Runtime.InteropServices.DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint Get91(uint index, out PadState state);
static int lib = 0;
// Buttons of every connected controller, merged; bit 16 = left trigger, bit 17 = right trigger.
public static int Pad() {
    int all = 0;
    for (uint i = 0; i < 4; i++) {
        PadState s = new PadState(); uint r = 1;
        try { if (lib == 0 || lib == 14) { r = Get14(i, out s); lib = 14; } }
        catch (System.Exception) { if (lib != 14) lib = 91; }
        try { if (lib == 91) r = Get91(i, out s); }
        catch (System.Exception) { lib = -1; }
        if (r != 0) continue;
        all |= s.buttons;
        if (s.lt > 120) all |= 0x10000;
        if (s.rt > 120) all |= 0x20000;
    }
    return all;
}
'@
        $script:InputReady = $true
    } catch { $script:InputReady = $false }
    return $script:InputReady
}

# Everything held right now: keyboard keys, then controller buttons.
function Get-Pressed {
    $held = @()
    for ($vk = 8; $vk -lt 0xE0; $vk++) {
        if ($vk -ge 0xA0 -and $vk -le 0xA5) { continue }          # left/right Shift, Ctrl, Alt: reported as SHIFT, CTRL, ALT
        if ($vk -eq 0x5B -or $vk -eq 0x5C) { continue }            # Windows keys
        if ($vk -ge 0xC3 -and $vk -le 0xDA) { continue }           # Windows' own key codes for controller buttons: the controller is read below
        if ([Lmg.Native]::GetAsyncKeyState($vk) -band 0x8000) { $held += (Get-KeyName $vk) }
    }
    $pad = [Lmg.Native]::Pad()
    for ($i = 0; $i -lt 16; $i++) { if ($PadBits[$i] -and ($pad -band $PadBits[$i])) { $held += $PadNames[$i] } }
    if ($pad -band 0x10000) { $held += 'PAD_LT' }
    if ($pad -band 0x20000) { $held += 'PAD_RT' }
    return $held
}

function Clear-Typed {
    try { while ([Console]::KeyAvailable) { [void][Console]::ReadKey($true) } } catch { }
}

# Waits for one key or controller button. Esc = $null (keep what was there).
function Read-Press($prompt) {
    if (-not (Start-Input)) {
        while ($true) {
            $typed = Read-Host "$prompt Type its name, for example F9, PAD_RB or PAD_RB+PAD_X (Enter = keep)"
            if (-not "$typed".Trim()) { return $null }
            $parts = @("$typed".Split('+') | ForEach-Object { Test-KeyName $_ })
            if ($parts.Count -le 3 -and $parts -notcontains $null -and $parts -notcontains 'NONE') { return ($parts -join '+') }
            Say '  That name is not known. Names are listed at the top of mods\ManualGears\ManualGears.ini.' 'Yellow'
        }
    }
    Write-Host "$prompt " -NoNewline -ForegroundColor White
    Write-Host 'Press it now (Esc = keep): ' -NoNewline
    while (@(Get-Pressed).Count) { Start-Sleep -Milliseconds 30 }   # whatever is still held from the menu
    # Everything held between the first press and letting go of all of it is one combination, in the order pressed.
    $combo = @()
    while ($true) {
        Start-Sleep -Milliseconds 15
        $held = @(Get-Pressed)
        if (-not $held.Count) { if ($combo.Count) { break } else { continue } }
        foreach ($h in $held) { if ($combo -notcontains $h) { $combo += $h } }
    }
    Clear-Typed
    if ($combo -contains '0x1B') { Write-Host 'kept'; return $null }
    if ($combo.Count -gt 3) { Write-Host ($combo -join '+') -NoNewline; Say '   too many at once: three is the most. Try again.' 'Yellow'; return (Read-Press $prompt) }
    $name = $combo -join '+'
    Write-Host $name -ForegroundColor Green
    return $name
}

# What else uses a key or button, as far as files in the LarpCity folder tell: the game's own keyboard controls
# (controls.ini), the Custom Radio mod (radio.ini) and the fixed keys of the runner, VISE and the Speedometer mod.
function Get-OtherUses($root) {
    $uses = @{}
    function Add-Use($name, $what) { if ($name) { if (-not $uses.ContainsKey($name)) { $uses[$name] = @() }; $uses[$name] += $what } }
    $controls = Join-Path $root 'controls.ini'
    if (Test-Path -LiteralPath $controls) {
        foreach ($line in @(Get-Content -LiteralPath $controls)) {
            if ($line -match '^\s*([A-Za-z0-9_]+)\s*=\s*(.+)$') {
                $what = $Matches[1]
                foreach ($k in $Matches[2].Split(',')) { $n = Test-KeyName $k; if ($n -and $n -ne 'NONE') { Add-Use $n "the game ($what)" } }
            }
        }
    }
    $radio = Join-Path $root 'bin\plugins\gta6-custom-radio\radio.ini'
    if (Test-Path -LiteralPath $radio) {
        $alias = @{ 'PGUP' = 'PAGEUP'; 'PGDN' = 'PAGEDOWN'; 'NUMPLUS' = 'NUMADD'; 'NUMMINUS' = 'NUMSUBTRACT'; '=' = 'PLUS'; '-' = 'MINUS'; '[' = 'LBRACKET'; ']' = 'RBRACKET'; ',' = 'COMMA' }
        foreach ($line in @(Get-Content -LiteralPath $radio)) {
            if ($line -match '^\s*(key|pad)_([A-Za-z0-9_]+)\s*=\s*(\S+)\s*$') {
                $kind = $Matches[1]; $what = $Matches[2].Replace('_', ' '); $v = $Matches[3].ToUpper()
                if ($kind -eq 'pad') { if ($v -notmatch '\+') { Add-Use (Test-KeyName "PAD_$v") "Custom Radio ($what)" } }
                else { if ($alias.ContainsKey($v)) { $v = $alias[$v] }; Add-Use (Test-KeyName $v) "Custom Radio ($what)" }
            }
        }
    }
    Add-Use 'F10' 'the runner (controls menu)'
    if (Test-Path -LiteralPath (Join-Path $root 'bin\vise_core.dll')) { Add-Use 'INSERT' 'VISE (menu)'; Add-Use 'F4' 'VISE (menu)' }
    if ((Test-Path -LiteralPath (Join-Path $root 'mods\Speedometer.asi')) -or (Test-Path -LiteralPath (Join-Path $root 'bin\plugins\Speedometer.asi'))) {
        Add-Use 'NUMMULTIPLY' 'Speedometer (arrange mode)'
    }
    return $uses
}

function Split-Bind($value) { return @("$value".Split(',') | ForEach-Object { $_.Trim().ToUpper() } | Where-Object { $_ -and $_ -ne 'NONE' }) }

# Lines about keys that something else uses too. Empty when there are none.
function Get-Clashes($root, $ini) {
    $uses = Get-OtherUses $root
    $out = @()
    foreach ($a in @(@('key_up', 'PAGEUP', 'shift up'), @('key_down', 'PAGEDOWN', 'shift down'), @('key_toggle', 'END', 'manual on/off'))) {
        foreach ($k in (Split-Bind (Get-Ini $ini $a[0] $a[1]))) {
            if ($uses.ContainsKey($k)) { $out += ("  {0} ({1}) is also used by {2}" -f $k, $a[2], (($uses[$k] | Select-Object -Unique) -join ', ')) }
        }
    }
    return $out
}

function Choose-Keys($root, $ini) {
    $uses = Get-OtherUses $root
    Say ''
    Say 'Keys and controller buttons' 'White'
    Say 'For each action, press the keyboard key or controller button you want. Good to know:'
    Say '  - A single controller button also keeps what it already does in the game, so pick one you do not need while driving.'
    Say '  - Extra paddles (Xbox Elite, back buttons) are not buttons of their own. Map the paddle to a keyboard key'
    Say '    in the controller''s own app first, then press the paddle here.'
    Say '  - The left trigger is the brake and reverse; do not use it for shifting.'
    Say '  - Two or three together (for example RB + X): hold the first, press the others, then let go of all of them.'
    Say '    In the game, with VISE, the later buttons then only shift: X does not also do what X normally does.'
    Say '    The first button (RB) still does its normal thing, so pick a first button that is harmless while driving.'
    $chosen = @{}
    foreach ($a in @(@('key_up', 'PAGEUP', 'Shift up'), @('key_down', 'PAGEDOWN', 'Shift down'), @('key_toggle', 'END', 'Manual on/off'))) {
        $key = $a[0]; $current = Get-Ini $ini $key $a[1]
        $picked = @()
        while ($true) {
            Say ''
            $now = $(if ($picked.Count) { $picked -join ', ' } else { $current })
            $name = Read-Press ("{0} (now {1})." -f $a[2], $now)
            if (-not $name) { break }
            $taken = @($chosen.Keys | Where-Object { $chosen[$_] -contains $name })
            if ($taken.Count) { Say "  $name is already your choice for another action here. Pick a different one." 'Yellow'; continue }
            if ($picked -contains $name) { continue }
            if ($uses.ContainsKey($name)) {
                Say ("  {0} is also used by {1}. Both would react to it." -f $name, (($uses[$name] | Select-Object -Unique) -join ', ')) 'Yellow'
                if (-not (YesNo "Use $name anyway? N lets you pick another.")) { continue }
            }
            $picked += $name
            if ($picked.Count -ge 4) { break }
            if (-not (YesNo 'Add another key or button for the same action, for example a controller button as well as a key?')) { break }
        }
        $chosen[$key] = $(if ($picked.Count) { $picked } else { Split-Bind $current })
    }
    Say ''
    foreach ($key in 'key_up', 'key_down', 'key_toggle') {
        $value = $(if ($chosen[$key].Count) { $chosen[$key] -join ', ' } else { 'NONE' })
        if ($value -ne (Get-Ini $ini $key '')) { Set-Ini $ini $key $value } else { Say "  kept       $key=$value" 'DarkGray' }
    }
}

# Only the keys: the mod's files stay as they are, and the game may be running (the mod reads the ini again by itself).
function Change-Keys($root) {
    $ini = Join-Path $root 'mods\ManualGears\ManualGears.ini'
    $installed = (Test-Path -LiteralPath (Join-Path $root 'mods\ManualGears.asi')) -or (Test-Path -LiteralPath (Join-Path $root 'bin\plugins\ManualGears.asi'))
    if (-not $installed) {
        Say ''
        Say 'Manual Gears is not installed in this folder yet, so it is installed first.' 'Yellow'
        Install $root 'keys'
        return
    }
    try {
        Move-OldFiles $root
        if (-not (Test-Path -LiteralPath $ini)) { Put (Join-Path $Files 'mods\ManualGears.ini') $ini }
        Choose-Keys $root $ini
    } catch { Fail $_.Exception.Message }
    Show-Keys $root $ini
    if (Test-GameRunning $root) { Say 'The game is running: the new keys work within a few seconds.' 'Green' }
}

function Show-Keys($root, $ini) {
    Say ''
    Say ("Shift up: {0}    Shift down: {1}    Manual on/off: {2}" -f (Get-Ini $ini 'key_up' 'PAGEUP'), (Get-Ini $ini 'key_down' 'PAGEDOWN'), (Get-Ini $ini 'key_toggle' 'END'))
    Say ("The game starts in: {0}    Overlay: {1}" -f $(if ((Get-Ini $ini 'start' 'auto') -ieq 'manual') { 'manual' } else { 'automatic' }), $(if ((Get-Ini $ini 'overlay' 'on') -match '^(off|0)$') { 'off' } else { 'on' }))
    $clashes = @(Get-Clashes $root $ini)
    if ($clashes.Count) {
        Say ''
        Say 'Shared keys: these do something else as well, so both would react.' 'Yellow'
        $clashes | ForEach-Object { Say $_ 'Yellow' }
        Say 'To change them, run this again and pick "Change keybindings", or edit mods\ManualGears\ManualGears.ini.' 'Yellow'
    }
}

# Versions before 1.0.3 kept the settings and the readme loose in mods. They move into mods\ManualGears.
function Move-OldFiles($root) {
    $mods = Join-Path $root 'mods'
    $own = Join-Path $mods 'ManualGears'
    $oldIni = Join-Path $mods 'ManualGears.ini'
    $ini = Join-Path $own 'ManualGears.ini'
    if (Test-Path -LiteralPath $oldIni) {
        if (-not (Test-Path -LiteralPath $own)) { [void](New-Item -ItemType Directory -Path $own -Force) }
        if (-not (Test-Path -LiteralPath $ini)) { Move-Item -LiteralPath $oldIni -Destination $ini; Say "  moved      $oldIni -> mods\ManualGears (your settings)" }
        elseif (Same-File $oldIni $ini) { Remove-Item -LiteralPath $oldIni -Force; Say "  removed    $oldIni (same as the one in mods\ManualGears)" }
        else {
            $spare = Join-Path $own 'ManualGears.old.ini'
            Move-Item -LiteralPath $oldIni -Destination $spare -Force
            Say "  moved      $oldIni -> mods\ManualGears\ManualGears.old.ini (not used; the settings in mods\ManualGears stay)"
        }
    }
    $oldReadme = Join-Path $mods 'ManualGears-README.txt'
    if (Test-Path -LiteralPath $oldReadme) { Remove-Item -LiteralPath $oldReadme -Force; Say "  removed    $oldReadme (now mods\ManualGears\README.txt)" }
}

# $setup: 'new' (install; asks for default keys or your own, how vehicles start, and the overlay), 'keep' (update: settings stay as they are)
#         or 'keys' (install, then ask for keys and controller buttons)
function Install($root, $setup) {
    foreach ($need in 'mods\ManualGears.asi', 'mods\ManualGears.ini', 'mods\ManualGears-README.txt', 'vicehook\ViceHook.dll') {
        if (-not (Test-Path -LiteralPath (Join-Path $Files $need))) { Fail "the installer's own file 'files\$need' is missing. Extract the whole zip first, then run this again." }
    }
    if (Test-GameRunning $root) { Fail 'the game is running. Close it and run this again.' }

    $mods = Join-Path $root 'mods'
    $hasVise = Test-Path -LiteralPath (Join-Path $root 'bin\vise_core.dll')
    $hasViceHook = Test-Path -LiteralPath (Join-Path $mods 'ViceHook.dll')
    Say ''
    Say "Installing LarpCity Manual Gears $Version into" 'White'
    Say "  $root"
    if ($hasVise -and $hasViceHook) { Say 'Script hook: VISE and ViceHook are BOTH installed. Two script hooks can conflict; the mod is installed for both, nothing is removed.' 'Yellow' }
    elseif ($hasVise)     { Say 'Script hook: VISE found (bin\vise_core.dll). ViceHook is not added.' 'Green' }
    elseif ($hasViceHook) { Say 'Script hook: ViceHook found (mods\ViceHook.dll). It is left as it is.' 'Green' }
    else                  { Say 'Script hook: none found. ViceHook 0.9.0 is added (mods\ViceHook.dll).' 'Green' }
    Say ''

    $ini = Join-Path $mods 'ManualGears\ManualGears.ini'
    $keys = $(if ($setup -eq 'keys') { 'choose' } else { 'keep' })
    $options = @{}
    if ($setup -eq 'new' -and -not $Quiet) {
        $keys = $(if (YesNo 'Use the default key bindings (Page Up / Page Down to shift, End for manual on/off)? N lets you press your own keys or controller buttons.') { 'default' } else { 'choose' })
        $options['start'] = $(if (YesNo 'Should the game start in manual mode? N = it starts in automatic. Either way the mode selection key switches it for every vehicle.') { 'manual' } else { 'auto' })
        $options['overlay'] = $(if (YesNo 'Show the gear on screen while manual is on (the "MANUAL 3" text)? Recommended if you don''t have the LarpSpeedometer mod.') { 'on' } else { 'off' })
    }
    if ($setup -eq 'keep' -and -not (Test-Path -LiteralPath (Join-Path $mods 'ManualGears.asi')) -and -not (Test-Path -LiteralPath (Join-Path $root 'bin\plugins\ManualGears.asi'))) {
        Say 'Manual Gears was not installed here before: this is a new install.' 'Yellow'
    }
    try {
        if (-not $hasVise -and -not $hasViceHook) {
            Put (Join-Path $Files 'vicehook\ViceHook.dll') (Join-Path $mods 'ViceHook.dll')
            Put (Join-Path $Files 'vicehook\ViceHook-LICENSE.txt') (Join-Path $mods 'ViceHook-LICENSE.txt')
        }
        # The plugin goes where the script hook loads it from: bin\plugins for VISE, mods (beside ViceHook.dll) for ViceHook.
        $visePlugin = Join-Path $root 'bin\plugins\ManualGears.asi'
        $hookPlugin = Join-Path $mods 'ManualGears.asi'
        if ($hasVise -or (Test-Path -LiteralPath $visePlugin)) { Put (Join-Path $Files 'mods\ManualGears.asi') $visePlugin }
        if ($hasViceHook -or -not $hasVise) { Put (Join-Path $Files 'mods\ManualGears.asi') $hookPlugin }
        elseif (Test-Path -LiteralPath $hookPlugin) { Remove-Item -LiteralPath $hookPlugin -Force; Say "  removed    $hookPlugin (not needed there: VISE loads the one in bin\plugins)" }
        Move-OldFiles $root
        Put (Join-Path $Files 'mods\ManualGears-README.txt') (Join-Path $mods 'ManualGears\README.txt')
        if (Test-Path -LiteralPath $ini) { Say "  kept       $ini (your settings)" 'DarkGray' }
        else { Put (Join-Path $Files 'mods\ManualGears.ini') $ini }
        foreach ($o in 'start', 'overlay') { if ($options.ContainsKey($o) -and (Get-Ini $ini $o '') -ne $options[$o]) { Set-Ini $ini $o $options[$o] } }
        if ($keys -eq 'default') {
            foreach ($d in @(@('key_up', 'PAGEUP'), @('key_down', 'PAGEDOWN'), @('key_toggle', 'END'))) { if ((Get-Ini $ini $d[0] '') -ne $d[1]) { Set-Ini $ini $d[0] $d[1] } }
        }
        if ($keys -eq 'choose') { Choose-Keys $root $ini }
    } catch {
        Fail "$($_.Exception.Message). The install is incomplete: close the game and anything using these files, then run this again."
    }

    Say ''
    Say 'Done. Start the game and get in a car.' 'Green'
    Show-Keys $root $ini
    Say 'All settings are in mods\ManualGears\ManualGears.ini; the mod reads changes while the game runs. More in mods\ManualGears\README.txt.'
}

function Uninstall($root) {
    if (Test-GameRunning $root) { Fail 'the game is running. Close it and run this again.' }
    $mods = Join-Path $root 'mods'
    Say ''
    Say 'Removing LarpCity Manual Gears from' 'White'
    Say "  $root"
    Say ''
    try {
        Move-OldFiles $root
        $own = Join-Path $mods 'ManualGears'
        foreach ($f in (Join-Path $mods 'ManualGears.asi'), (Join-Path $root 'bin\plugins\ManualGears.asi'), (Join-Path $own 'README.txt')) {
            if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force; Say "  removed    $f" }
        }
        $ini = Join-Path $own 'ManualGears.ini'
        if (Test-Path -LiteralPath $ini) {
            $all = $false
            if (-not $Quiet) { $all = YesNo 'Also delete your settings (mods\ManualGears\ManualGears.ini)?' }
            if ($all) { Remove-Item -LiteralPath $ini -Force; Say "  removed    $ini" }
            else { Say "  kept       $ini (your settings)" 'DarkGray' }
        }
        if ((Test-Path -LiteralPath $own) -and -not @(Get-ChildItem -LiteralPath $own -Force).Count) { Remove-Item -LiteralPath $own -Force; Say "  removed    $own" }
    } catch { Fail $_.Exception.Message }
    Say ''
    Say 'Done. ViceHook and VISE were not touched: other mods may use them.' 'Green'
}

Say "LarpCity Manual Gears $Version" 'Cyan'
if (-not $Mode) {
    Say ''
    Say '  [1] Install                 choose key bindings, start mode and overlay'
    Say '  [2] Update                  newer files, your previous settings are kept'
    Say '  [3] Change keybindings      press the key or controller button for each action'
    Say '  [4] Uninstall'
    Say '  [Q] Quit'
    $pick = Read-Host 'Choose'
    $Mode = @{ '1' = '/install'; '2' = '/update'; '3' = '/keys'; '4' = '/uninstall' }["$pick".Trim()]
    if (-not $Mode) { exit 0 }
}
if ('/install', '/update', '/keys', '/uninstall' -notcontains $Mode) { Fail "unknown option '$Mode'. Use /install, /update, /keys or /uninstall." }
if ($Mode -eq '/keys' -and $Quiet) { Fail '/keys asks you to press keys, so it cannot be used with /quiet.' }
if ($Target) {
    $Root = Resolve-Root $Target
    if (-not $Root) { Fail "'$Target' is not a LarpCity folder (no bin\larp.exe in it)." }
} elseif ($Quiet) { Fail 'with /quiet the LarpCity folder must be given.' }
else { $Root = Choose-Root }

if ($Mode -eq '/uninstall') { Uninstall $Root } elseif ($Mode -eq '/keys') { Change-Keys $Root } else { Install $Root @{ '/install' = 'new'; '/update' = 'keep' }[$Mode] }
Finish 0
