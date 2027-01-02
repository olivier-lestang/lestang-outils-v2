$ErrorActionPreference = 'Stop'
$log = 'godot-socle.txt'
$cachePath = $env:GODOT_CACHE_PATH
$versionString = $env:GODOT_VERSION
$tag = $env:GODOT_RELEASE_TAG
$templateSha = $env:GODOT_TEMPLATE_SHA256

function Write-Log([string]$Message) {
  Add-Content -LiteralPath $log -Value $Message
}

function Get-FileSha256([string]$Path) {
  $stream = [System.IO.File]::OpenRead($Path)
  try {
    $hasher = [System.Security.Cryptography.SHA256]::Create()
    try {
      return [System.BitConverter]::ToString($hasher.ComputeHash($stream)).Replace('-', '').ToLowerInvariant()
    } finally {
      $hasher.Dispose()
    }
  } finally {
    $stream.Dispose()
  }
}

function Test-TemplateVersion([string]$Path) {
  if (-not (Test-Path -LiteralPath $Path)) { return $false }
  $text = (Get-Content -Raw -LiteralPath $Path).Trim()
  return ($text -eq $versionString -or $text -eq $templateVersion)
}

try {
  Write-Log '===== the pinned Godot export templates ====='
  if (-not $cachePath -or -not $versionString -or -not $tag -or -not $templateSha -or -not $env:APPDATA) {
    throw 'the pin of the Godot export templates is unreadable'
  }
  $templateVersion = ($versionString -split '\.official\.')[0]
  $templatesDir = Join-Path $env:APPDATA ("Godot\export_templates\" + $templateVersion)
  $marker = Join-Path $templatesDir '.lestang-export-templates-pin.json'
  $releaseName = 'windows_release_x86_64.exe'
  $required = @($releaseName, 'version.txt')
  $allowed = @($required) + @(
    'D3D12Core.x86_64.dll',
    'd3d12SDKLayers.x86_64.dll',
    'WinPixEventRuntime.x86_64.dll',
    'accesskit.x86_64.dll',
    'libEGL.x86_64.dll',
    'libGLESv2.x86_64.dll'
  )

  $validMarker = $false
  if (Test-Path -LiteralPath $marker) {
    try {
      $markerObject = Get-Content -Raw -LiteralPath $marker | ConvertFrom-Json
      $installed = @($markerObject.entries | Where-Object { $_ })
      $validMarker = ($markerObject.version_string -eq $versionString -and
        $markerObject.sha256_export_templates -eq $templateSha -and
        $installed.Count -ge $required.Count)
      foreach ($name in $installed) {
        if (-not (Test-Path -LiteralPath (Join-Path $templatesDir $name))) { $validMarker = $false }
      }
      if (-not (Test-TemplateVersion (Join-Path $templatesDir 'version.txt'))) { $validMarker = $false }
    } catch {
      Write-Log 'the template marker is unreadable, the pinned archive will be read again'
      $validMarker = $false
    }
  }
  if ($validMarker) {
    Write-Log "the installed export templates answer $versionString"
    Get-Content -LiteralPath $log
    exit 0
  }

  New-Item -ItemType Directory -Force -Path $templatesDir | Out-Null
  $archiveName = 'Godot_v' + $tag + '_export_templates.tpz'
  $candidates = @(
    (Join-Path $templatesDir $archiveName),
    (Join-Path $cachePath $archiveName)
  ) | Select-Object -Unique
  $archivePath = $null
  foreach ($candidate in $candidates) {
    if (-not (Test-Path -LiteralPath $candidate)) { continue }
    $got = Get-FileSha256 $candidate
    if ($got -eq $templateSha) {
      $archivePath = $candidate
      Write-Log "the verified export templates answer $candidate"
      break
    }
    Write-Log "the archive $candidate answers $got, the pin is $templateSha"
  }

  if ($null -eq $archivePath) {
    New-Item -ItemType Directory -Force -Path $cachePath | Out-Null
    $archivePath = Join-Path $cachePath $archiveName
    $url = 'https://github.com/godotengine/godot-builds/releases/download/' + $tag + '/' + $archiveName
    Write-Log "downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $archivePath
    $got = Get-FileSha256 $archivePath
    if ($got -ne $templateSha) {
      throw "the downloaded export templates answer $got, the pin is $templateSha"
    }
  }

  Add-Type -AssemblyName System.IO.Compression
  Add-Type -AssemblyName System.IO.Compression.FileSystem
  $archive = [System.IO.Compression.ZipFile]::OpenRead($archivePath)
  try {
    $entries = @($archive.Entries | Where-Object { $allowed -contains $_.Name })
    $installed = @($entries | ForEach-Object { $_.Name })
    foreach ($name in $required) {
      if ($installed -notcontains $name) { throw "the pinned archive carries no $name" }
    }
    foreach ($entry in $entries) {
      $destination = Join-Path $templatesDir $entry.Name
      if (Test-Path -LiteralPath $destination) { Remove-Item -LiteralPath $destination -Force }
      [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $destination)
      Write-Log "installed $($entry.Name)"
    }
  } finally {
    $archive.Dispose()
  }
  if (-not (Test-TemplateVersion (Join-Path $templatesDir 'version.txt'))) {
    throw 'the installed export template version does not answer the SDK pin'
  }
  $markerObject = [ordered]@{
    version_string = $versionString
    sha256_export_templates = $templateSha
    entries = $installed
  }
  Set-Content -LiteralPath $marker -Value ($markerObject | ConvertTo-Json) -Encoding UTF8
  Write-Log "the export templates of $versionString are ready"
  Get-Content -LiteralPath $log
  exit 0
} catch {
  Write-Log "the export templates failed: $($_.Exception.Message)"
  Get-Content -LiteralPath $log
  exit 1
}
