# Builds the release zips into dist\ from build\ManualGears.asi. Run build.cmd first.
#   powershell -ExecutionPolicy Bypass -File tools\package.ps1 -ViceHook <folder with ViceHook.dll and ViceHook-LICENSE.txt>
param([Parameter(Mandatory = $true)][string]$ViceHook)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = ([regex]'kVersion\[\] = "([^"]+)"').Match((Get-Content -Raw (Join-Path $root 'src\ManualGears.cpp'))).Groups[1].Value
if (-not $version) { throw 'version not found in src\ManualGears.cpp' }
$installer = Join-Path $root 'installer\Install-LarpManualGears.cmd'
if ((Get-Content -Raw $installer) -notmatch ("\`$Version = '" + [regex]::Escape($version) + "'")) { throw "the installer's version is not $version" }
$dist = Join-Path $root 'dist'
$stage = Join-Path $dist 'stage'
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
$asi = Join-Path $root 'build\ManualGears.asi'

# 1: the installer
$a = Join-Path $stage 'installer'
New-Item -ItemType Directory -Force (Join-Path $a 'files\mods'), (Join-Path $a 'files\vicehook') | Out-Null
Copy-Item $installer $a
Copy-Item $asi, (Join-Path $root 'ManualGears.ini'), (Join-Path $root 'installer\ManualGears-README.txt') (Join-Path $a 'files\mods')
Copy-Item (Join-Path $ViceHook 'ViceHook.dll'), (Join-Path $ViceHook 'ViceHook-LICENSE.txt') (Join-Path $a 'files\vicehook')

# 2: manual install, mod only. No ini: the mod writes it on first run, so an update never replaces your settings.
$b = Join-Path $stage 'manual'
New-Item -ItemType Directory -Force (Join-Path $b 'mods'), (Join-Path $b 'bin\plugins') | Out-Null
Copy-Item $asi (Join-Path $b 'mods'); Copy-Item $asi (Join-Path $b 'bin\plugins')
New-Item -ItemType Directory -Force (Join-Path $b 'mods\ManualGears') | Out-Null
Copy-Item (Join-Path $root 'installer\ManualGears-README.txt') (Join-Path $b 'mods\ManualGears\README.txt')

$zips = @{ "LarpManualGears-$version-installer.zip" = $a; "LarpManualGears-$version.zip" = $b }
$sums = foreach ($name in ($zips.Keys | Sort-Object)) {
    $zip = Join-Path $dist $name
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $zips[$name] '*') -DestinationPath $zip
    '{0}  {1}' -f (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower(), $name
}
Set-Content (Join-Path $dist 'SHA256SUMS.txt') $sums -Encoding ASCII
$sums
