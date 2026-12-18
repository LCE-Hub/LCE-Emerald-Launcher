param(
  [string]$Version = '',
  [string]$Product = 'Emerald Legacy Launcher',
  [string]$Manufacturer = 'LCE-Hub',
  [string]$Homepage = 'https://github.com/LCE-Hub/LCE-Emerald-Launcher',
  [string]$BundleId = 'com.emerald.legacy',
  [string]$Executable = 'emerald-legacy-launcher.exe',
  [string]$Dist = 'dist',
  [string]$Out = '.',
  [string]$Arch = 'x64',
  [string]$UpgradeCode = '{7E926D08-7C49-5A03-9848-C33296FB349D}',
  [string]$Icon = '',
  [string]$WixToolset = '',
  [string[]]$Scheme = @('emerald', 'emeraldlauncher', 'discord-1482504445152460871')
)

$ErrorActionPreference = 'Stop'
$script:projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
function ConvertTo-XmlEscaped {
  param([string]$Value)
  return [System.Security.SecurityElement]::Escape($Value)
}

function Get-ProjectVersion {
  $cmake = Join-Path $script:projectRoot 'CMakeLists.txt'
  if (!(Test-Path -LiteralPath $cmake)) {
    return '0.0.0'
  }
  $match = Select-String -LiteralPath $cmake -Pattern 'VERSION ([0-9][0-9.]*)' | Select-Object -First 1
  if ($match -and $match.Matches.Count -gt 0) {
    return $match.Matches[0].Groups[1].Value
  }
  return '0.0.0'
}

function ConvertTo-MsiVersion {
  param([string]$Value)
  $core = ($Value -split '[-+]', 2)[0]
  $parts = @($core.Split('.'))
  while ($parts.Count -lt 3) {
    $parts += '0'
  }
  if ($parts.Count -gt 3) {
    $parts = @($parts[0..2])
  }
  $numbers = @()
  foreach ($part in $parts) {
    if ($part -notmatch '^\d+$') {
      throw "MSI version component is not numeric: $part"
    }
    $numbers += [int]$part
  }
  if ($numbers[0] -gt 255 -or $numbers[1] -gt 255 -or $numbers[2] -gt 65535) {
    throw "MSI version is out of range: $Value"
  }
  $build = 0
  if ($Value -match '^[^-+]*-([^+]+)') {
    $pre = $Matches[1]
    if ($pre -match '^\d+$') {
      $build = [int]$pre
    }
  } elseif ($Value -match '\+([^+]+)$') {
    $metadata = $Matches[1]
    if ($metadata -match '^\d+$') {
      $build = [int]$metadata
    }
  }
  if ($build -gt 65535) {
    $build = 0
  }
  return ('{0}.{1}.{2}.{3}' -f $numbers[0], $numbers[1], $numbers[2], $build)
}

function Resolve-WixToolset {
  param([string]$Hint)
  $candidates = @()
  if ($Hint) {
    $candidates += $Hint
  }
  if ($env:WIX_TOOLSET_BIN) {
    $candidates += $env:WIX_TOOLSET_BIN
  }
  $command = Get-Command candle.exe -ErrorAction SilentlyContinue
  if ($command) {
    $candidates += (Split-Path -Parent $command.Source)
  }
  $roots = @()
  $localPrograms = ''
  if ($env:LOCALAPPDATA) {
    $localPrograms = Join-Path $env:LOCALAPPDATA 'Programs'
  }
  $programFiles = @(${env:ProgramFiles(x86)}, $env:ProgramFiles, $localPrograms)
  foreach ($root in $programFiles) {
    if ($root -and (Test-Path -LiteralPath $root)) {
      $wixMatches = Get-ChildItem -LiteralPath $root -Directory -Filter 'WiX Toolset v3.*' -ErrorAction SilentlyContinue
      foreach ($wixMatch in $wixMatches) {
        $roots += (Join-Path $wixMatch.FullName 'bin')
      }
    }
  }
  $candidates += $roots
  foreach ($candidate in $candidates) {
    if ($candidate -and (Test-Path -LiteralPath (Join-Path $candidate 'candle.exe'))) {
      return (Resolve-Path -LiteralPath $candidate).Path
    }
  }
  throw 'WiX Toolset 3 binaries not found. Install wixtoolset or set WIX_TOOLSET_BIN.'
}

function ConvertTo-RtfText {
  param([string]$Value)
  $builder = New-Object System.Text.StringBuilder
  foreach ($character in $Value.ToCharArray()) {
    $code = [int]$character
    if ($character -eq '\') {
      [void]$builder.Append('\\')
    } elseif ($character -eq '{') {
      [void]$builder.Append('\{')
    } elseif ($character -eq '}') {
      [void]$builder.Append('\}')
    } elseif ($character -eq "`r") {
      continue
    } elseif ($character -eq "`n") {
      [void]$builder.Append('\par ')
    } elseif ($code -gt 127) {
      [void]$builder.Append(('\u{0:X4}?' -f $code))
    } else {
      [void]$builder.Append($character)
    }
  }
  return $builder.ToString()
}

function Get-DirectoryId {
  param([string]$RelativeDirectory)
  $relative = ($RelativeDirectory -replace '/', '\').Trim('\')
  if ([string]::IsNullOrEmpty($relative)) {
    return 'INSTALLDIR'
  }
  if ($script:dirMap.ContainsKey($relative)) {
    return $script:dirMap[$relative].Id
  }
  $parent = Split-Path -Parent $relative
  if ($parent -eq $relative) {
    $parent = ''
  }
  $parentId = Get-DirectoryId $parent
  $script:dirCounter++
  $id = 'D' + $script:dirCounter
  $node = @{
    Id       = $id
    Name     = Split-Path -Leaf $relative
    Parent   = $parentId
    Children = New-Object System.Collections.Generic.List[string]
    Files    = New-Object System.Collections.Generic.List[object]
  }
  $script:dirMap[$relative] = $node
  if ([string]::IsNullOrEmpty($parent)) {
    $script:rootChildren.Add($relative)
  } else {
    $script:dirMap[$parent].Children.Add($relative)
  }
  return $id
}

function Write-DirectoryNode {
  param(
    [string]$RelativeDirectory,
    [int]$Indent
  )
  $padding = ' ' * $Indent
  $isRoot = [string]::IsNullOrEmpty($RelativeDirectory)
  if ($isRoot) {
    $nodeFiles = $script:rootFiles
    $nodeChildren = $script:rootChildren
  } else {
    $node = $script:dirMap[$RelativeDirectory]
    $nodeFiles = $node.Files
    $nodeChildren = $node.Children
    Write-Output ('{0}<Directory Id="{1}" Name="{2}">' -f $padding, $node.Id, (ConvertTo-XmlEscaped $node.Name))
    $padding = ' ' * ($Indent + 2)
  }
  foreach ($entry in $nodeFiles) {
    Write-Output ('{0}<Component Id="{1}" Guid="*" Win64="$(var.Win64)">' -f $padding, $entry.ComponentId)
    Write-Output ('{0}  <File Id="{1}" Source="{2}" KeyPath="yes" Checksum="yes" />' -f $padding, $entry.FileId, (ConvertTo-XmlEscaped $entry.Source))
    Write-Output ('{0}</Component>' -f $padding)
  }
  foreach ($child in $nodeChildren) {
    if ($isRoot) {
      Write-DirectoryNode $child $Indent
    } else {
      Write-DirectoryNode $child ($Indent + 2)
    }
  }
  if (-not $isRoot) {
    $closing = ' ' * $Indent
    Write-Output ('{0}</Directory>' -f $closing)
  }
}

if ([string]::IsNullOrWhiteSpace($Version)) {
  $Version = Get-ProjectVersion
}
$msiVersion = ConvertTo-MsiVersion $Version
$distPath = (Resolve-Path -LiteralPath $Dist).Path
$outPath = (Resolve-Path -LiteralPath $Out -ErrorAction SilentlyContinue)
if ($null -eq $outPath) {
  New-Item -ItemType Directory -Force -Path $Out | Out-Null
  $outPath = (Resolve-Path -LiteralPath $Out).Path
} else {
  $outPath = $outPath.Path
}

$iconPath = $Icon
if ([string]::IsNullOrWhiteSpace($iconPath)) {
  $iconCandidates = @(
    (Join-Path $script:projectRoot 'resources/icon.ico'),
    (Join-Path $distPath 'emerald.ico'),
    (Join-Path $distPath 'icon.ico')
  )
  foreach ($candidate in $iconCandidates) {
    if (Test-Path -LiteralPath $candidate) {
      $iconPath = (Resolve-Path -LiteralPath $candidate).Path
      break
    }
  }
  if ([string]::IsNullOrWhiteSpace($iconPath)) {
    $fallback = Get-ChildItem -LiteralPath $distPath -Recurse -File -Filter '*.ico' | Select-Object -First 1
    if ($fallback) {
      $iconPath = $fallback.FullName
    }
  }
}

$toolset = Resolve-WixToolset $WixToolset
$candle = Join-Path $toolset 'candle.exe'
$light = Join-Path $toolset 'light.exe'
$uiExtension = Join-Path $toolset 'WixUIExtension.dll'
$utilExtension = Join-Path $toolset 'WixUtilExtension.dll'
foreach ($required in @($candle, $light, $uiExtension, $utilExtension)) {
  if (!(Test-Path -LiteralPath $required)) {
    throw "Missing WiX binary: $required"
  }
}

$buildDir = Join-Path $script:projectRoot ("build/wix-msi-$Arch")
if (Test-Path -LiteralPath $buildDir) {
  Remove-Item -LiteralPath $buildDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
if ([string]::IsNullOrWhiteSpace($iconPath)) {
  $iconPath = Join-Path $buildDir 'ProductIcon.ico'
  $iconBytes = [Convert]::FromBase64String('AAABAAEAAQEAAAEAIAAwAAAAFgAAACgAAAABAAAAAgAAAAEAIAAAAAAACAAAAAAAAAAAAAAAAAAAAAAAAAAAgP//AAAAAA==')
  [System.IO.File]::WriteAllBytes($iconPath, $iconBytes)
}

$licenseText = 'Emerald Legacy Launcher is licensed under the GNU General Public License version 3 or later.'
$licenseSource = Join-Path $script:projectRoot 'LICENSE'
if (Test-Path -LiteralPath $licenseSource) {
  $licenseText = Get-Content -LiteralPath $licenseSource -Raw
}
$licenseRtf = Join-Path $buildDir 'LICENSE.rtf'
$rtfContent = '{\rtf1\ansi\deff0{\fonttbl{\f0 Calibri;}}\f0\fs20 ' + (ConvertTo-RtfText $licenseText) + '}'
[System.IO.File]::WriteAllText($licenseRtf, $rtfContent, (New-Object System.Text.UTF8Encoding($false)))
$localeFile = Join-Path $buildDir 'locale.wxl'
$localeContent = '<?xml version="1.0" encoding="utf-8"?>' + [Environment]::NewLine + '<WixLocalization Culture="en-us" xmlns="http://schemas.microsoft.com/wix/2006/localization"></WixLocalization>'
[System.IO.File]::WriteAllText($localeFile, $localeContent, (New-Object System.Text.UTF8Encoding($false)))
$script:dirMap = @{}
$script:rootChildren = New-Object System.Collections.Generic.List[string]
$script:rootFiles = New-Object System.Collections.Generic.List[object]
$script:dirCounter = 0
$script:fileCounter = 0
$script:mainFound = $false
$script:componentRefs = New-Object System.Collections.Generic.List[string]
$files = Get-ChildItem -LiteralPath $distPath -Recurse -File | Sort-Object FullName
foreach ($file in $files) {
  $relative = $file.FullName.Substring($distPath.Length).TrimStart([char]'\', [char]'/')
  $relativeDirectory = Split-Path -Parent $relative
  if ([string]::IsNullOrEmpty($relativeDirectory) -or $relativeDirectory -eq '.') {
    $relativeDirectory = ''
  }
  $relativeDirectory = ($relativeDirectory -replace '/', '\').Trim('\')
  [void](Get-DirectoryId $relativeDirectory)
  if ($file.Name -ieq $Executable -and -not $script:mainFound) {
    $componentId = 'MainExecutable'
    $fileId = 'Path'
    $script:mainFound = $true
  } else {
    $script:fileCounter++
    $componentId = 'File' + $script:fileCounter
    $fileId = $componentId
  }
  $entry = @{
    ComponentId = $componentId
    FileId      = $fileId
    Source      = $file.FullName
  }
  if ([string]::IsNullOrEmpty($relativeDirectory)) {
    $script:rootFiles.Add($entry)
  } else {
    $script:dirMap[$relativeDirectory].Files.Add($entry)
  }
  $script:componentRefs.Add($componentId)
}
if (-not $script:mainFound) {
  throw "Main executable not found in $distPath : $Executable"
}

$deepLinks = New-Object System.Text.StringBuilder
foreach ($entry in $Scheme) {
  $escapedScheme = ConvertTo-XmlEscaped $entry
  $escapedBundle = ConvertTo-XmlEscaped $BundleId
  [void]$deepLinks.AppendLine('        <RegistryKey Root="HKLM" Key="Software\Classes\' + $escapedScheme + '">')
  [void]$deepLinks.AppendLine('          <RegistryValue Name="URL Protocol" Type="string" Value="" />')
  [void]$deepLinks.AppendLine('          <RegistryValue Type="string" Value="URL:' + $escapedBundle + ' protocol" />')
  [void]$deepLinks.AppendLine('          <RegistryKey Key="DefaultIcon">')
  [void]$deepLinks.AppendLine('            <RegistryValue Type="string" Value="&quot;[!Path]&quot;,0" />')
  [void]$deepLinks.AppendLine('          </RegistryKey>')
  [void]$deepLinks.AppendLine('          <RegistryKey Key="shell\open\command">')
  [void]$deepLinks.AppendLine('            <RegistryValue Type="string" Value="&quot;[!Path]&quot; &quot;%1&quot;" />')
  [void]$deepLinks.AppendLine('          </RegistryKey>')
  [void]$deepLinks.AppendLine('        </RegistryKey>')
}

$fileComponents = (Write-DirectoryNode '' 6) -join [Environment]::NewLine
$componentRefLines = @()
foreach ($componentId in $script:componentRefs) {
  $componentRefLines += ('      <ComponentRef Id="{0}" />' -f $componentId)
}

$iconElement = ''
if (-not [string]::IsNullOrWhiteSpace($iconPath)) {
  $iconElement = '    <Icon Id="ProductIcon" SourceFile="' + (ConvertTo-XmlEscaped $iconPath) + '" />'
}

$template = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'installer.wxs') -Raw
$rendered = $template
$replacements = [ordered]@{
  '@@PRODUCT_NAME@@'   = ConvertTo-XmlEscaped $Product
  '@@MANUFACTURER@@'   = ConvertTo-XmlEscaped $Manufacturer
  '@@HOMEPAGE@@'       = ConvertTo-XmlEscaped $Homepage
  '@@BUNDLE_ID@@'      = ConvertTo-XmlEscaped $BundleId
  '@@MSI_VERSION@@'    = $msiVersion
  '@@DISPLAY_VERSION@@' = ConvertTo-XmlEscaped $Version
  '@@UPGRADE_CODE@@'   = ConvertTo-XmlEscaped $UpgradeCode
  '@@LICENSE_RTF@@'    = ConvertTo-XmlEscaped $licenseRtf
  '@@ICON_ELEMENT@@'   = $iconElement
  '@@DEEP_LINK_KEYS@@' = $deepLinks.ToString().TrimEnd()
  '@@FILE_COMPONENTS@@' = $fileComponents
  '@@COMPONENT_REFS@@' = $componentRefLines -join [Environment]::NewLine
}
foreach ($key in $replacements.Keys) {
  $rendered = $rendered.Replace($key, [string]$replacements[$key])
}

$mainWxs = Join-Path $buildDir 'main.wxs'
[System.IO.File]::WriteAllText($mainWxs, $rendered, (New-Object System.Text.UTF8Encoding($false)))
$safeProduct = $Product -replace '[\\/:*?"<>|]', '_'
$msiName = "${safeProduct}_${Version}_${Arch}.msi"
$msiPath = Join-Path $outPath $msiName
$intermediateMsi = Join-Path $buildDir 'output.msi'
$candleArgs = @(
  '-nologo',
  '-arch', $Arch,
  '-ext', $uiExtension,
  '-ext', $utilExtension,
  "main.wxs",
  "-dEMERALD_ARCH=$Arch"
)
$lightArgs = @(
  '-nologo',
  '-o', $intermediateMsi,
  '-ext', $uiExtension,
  '-ext', $utilExtension,
  '-cultures:en-us',
  '-loc', $localeFile,
  'main.wixobj'
)

Push-Location $buildDir
try {
  & $candle @candleArgs
  if ($LASTEXITCODE -ne 0) {
    throw "candle.exe failed with exit code $LASTEXITCODE"
  }
  & $light @lightArgs
  if ($LASTEXITCODE -ne 0) {
    throw "light.exe failed with exit code $LASTEXITCODE"
  }
} finally {
  Pop-Location
}

Move-Item -LiteralPath $intermediateMsi -Destination $msiPath -Force
Write-Host "Built $msiPath"
