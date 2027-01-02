$ErrorActionPreference = 'Stop'
$log = 'godot-socle.txt'
$cachePath = $env:GODOT_CACHE_PATH
$versionString = $env:GODOT_VERSION
$tag = $env:GODOT_RELEASE_TAG
$sha = $env:GODOT_SHA256
$house = 'C:\tools\godot-4.7.2\Godot_v4.7.2-stable_win64_console.exe'
$marker = Join-Path $cachePath '.lestang-godot-pin.json'

function Write-Log([string]$Message) {
  Add-Content -LiteralPath $log -Value $Message
}

function Get-VersionOutput([string]$Path) {
  $output = & $Path --version 2>&1
  return "$output".Trim()
}

Write-Log '===== the pinned Godot SDK ====='
if (-not $cachePath -or -not $versionString -or -not $tag -or -not $sha) {
  Write-Log 'the pin of the Godot SDK is unreadable'
  Get-Content -LiteralPath $log
  exit 1
}

$cached = $null
$markerValid = $false
if (Test-Path -LiteralPath $cachePath) {
  $cached = Get-ChildItem -LiteralPath $cachePath -Recurse -Filter '*console*.exe' -ErrorAction SilentlyContinue |
    Select-Object -First 1
  if ($null -eq $cached) {
    $cached = Get-ChildItem -LiteralPath $cachePath -Recurse -Filter '*.exe' -ErrorAction SilentlyContinue |
      Select-Object -First 1
  }
  if (Test-Path -LiteralPath $marker) {
    $markerText = Get-Content -Raw -LiteralPath $marker
    $markerVersion = [regex]::Match($markerText, '"version_string":\s*"([^"]+)"').Groups[1].Value
    $markerSha = [regex]::Match($markerText, '"sha256_win64":\s*"([^"]+)"').Groups[1].Value
    $markerValid = ($markerVersion -eq $versionString -and $markerSha -eq $sha)
  }
}

$godot = $null
if ($null -ne $cached -and $markerValid) {
  $got = Get-VersionOutput $cached.FullName
  if ($got -eq $versionString) {
    $godot = $cached.FullName
    Write-Log "the tool cache answers $got"
  } elseif ([string]::IsNullOrEmpty($got)) {
    $godot = $cached.FullName
    Write-Log 'the restored SDK answers its pinned sha256, its version output is mute'
  } else {
    Write-Log 'the restored SDK answers another version, it will be rebuilt'
  }
}

if ($null -eq $godot -and (Test-Path -LiteralPath $house)) {
  $got = Get-VersionOutput $house
  if ($got -eq $versionString) {
    $godot = $house
    Write-Log "the house pin answers $got"
  }
}

# Download only when no valid cached or house SDK answered.
if ($null -eq $godot) {
  $archive = 'Godot_v' + $tag + '_win64.exe.zip'
  $url = 'https://github.com/godotengine/godot-builds/releases/download/' + $tag + '/' + $archive
  $zip = Join-Path $env:RUNNER_TEMP $archive
  Write-Log "downloading $url"
  Invoke-WebRequest -Uri $url -OutFile $zip
  $stream = [System.IO.File]::OpenRead($zip)
  try {
    $hasher = [System.Security.Cryptography.SHA256]::Create()
    $got = [System.BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
  } finally {
    $stream.Dispose()
  }
  Write-Log "the archive answers $got"
  if ($got -ne $sha) {
    Write-Log "the sha256 of the pin is $sha"
    Get-Content -LiteralPath $log
    exit 1
  }
  if (Test-Path -LiteralPath $cachePath) {
    Remove-Item -LiteralPath $cachePath -Recurse -Force
  }
  New-Item -ItemType Directory -Force -Path $cachePath | Out-Null
  Expand-Archive -LiteralPath $zip -DestinationPath $cachePath -Force
  $candidate = Get-ChildItem -LiteralPath $cachePath -Recurse -Filter '*console*.exe' |
    Select-Object -First 1
  if ($null -eq $candidate) {
    $candidate = Get-ChildItem -LiteralPath $cachePath -Recurse -Filter '*.exe' |
      Select-Object -First 1
  }
  if ($null -eq $candidate) {
    Write-Log 'the archive carries no executable'
    Get-Content -LiteralPath $log
    exit 1
  }
  $godot = $candidate.FullName
  $got = Get-VersionOutput $godot
  if ($got -eq $versionString) {
    Write-Log "the downloaded SDK answers $got"
  } elseif ([string]::IsNullOrEmpty($got)) {
    Write-Log 'the archive answers its sha256, its version output is mute'
  } else {
    Write-Log "the downloaded Godot answers $got, the pin is $versionString"
    Get-Content -LiteralPath $log
    exit 1
  }
  $markerObject = [ordered]@{
    version_string = $versionString
    release_tag = $tag
    sha256_win64 = $sha
  }
  Set-Content -LiteralPath $marker -Value ($markerObject | ConvertTo-Json) -Encoding UTF8
  Write-Log "the pin marker is written at $marker"
  Remove-Item -LiteralPath $zip -Force
}

if ($null -eq $godot) {
  Write-Log 'no SDK of the pin answered'
  Get-Content -LiteralPath $log
  exit 1
}
Add-Content -LiteralPath $env:GITHUB_ENV -Value "GODOT_EXE=$godot"
Add-Content -LiteralPath $env:GITHUB_OUTPUT -Value "GODOT_EXE=$godot"
Write-Log "GODOT_EXE=$godot"
Get-Content -LiteralPath $log
