# Lot 652: the house band answers with the pinned Godot. The
# script VERIFIES, it never installs: the SDKs of the band
# walked by hand ( tools/ci/godot-pin.json carries the pin )
# and an agent that carries the wrong Godot refuses honestly.
$ErrorActionPreference = 'Stop'
$pin = Join-Path $PSScriptRoot 'godot-pin.json'
$pinRaw = Get-Content -Raw -LiteralPath $pin
$versionString = [regex]::Match($pinRaw, '"version_string": *"([^"]+)"').Groups[1].Value
$templatesSha = [regex]::Match($pinRaw, '"sha256_export_templates": *"([^"]+)"').Groups[1].Value
$binary = 'C:\tools\godot-4.7.2\Godot_v4.7.2-stable_win64_console.exe'
$templates = Join-Path $env:APPDATA 'Godot\export_templates\4.7.2.stable\Godot_v4.7.2-stable_export_templates.tpz'
if (-not (Test-Path -LiteralPath $binary)) {
    throw "the pinned Godot binary is missing on this agent: $binary"
}
$got = & $binary --version
if ("$got".Trim() -ne $versionString) {
    throw "the Godot of this agent answers $got, the pin is $versionString"
}
if (-not (Test-Path -LiteralPath $templates)) {
    throw "the export templates of the pin are missing on this agent: $templates"
}
$stream = [System.IO.File]::OpenRead($templates)
try {
    $sha = [System.BitConverter]::ToString(
        [System.Security.Cryptography.SHA256]::Create().ComputeHash($stream)
    ).Replace('-', '').ToLowerInvariant()
} finally {
    $stream.Dispose()
}
if ($sha -ne $templatesSha) {
    throw "the export templates of this agent answer the wrong sha256, the pin is $templatesSha"
}
Write-Output "the house band answers with the pinned Godot $versionString"
