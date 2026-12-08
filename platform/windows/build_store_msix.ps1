param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[a-zA-Z0-9.-]{3,50}$')]
    [string]$IdentityName,
    [Parameter(Mandatory = $true)]
    [string]$Publisher,
    [Parameter(Mandatory = $true)]
    [string]$PublisherDisplayName,
    [Parameter(Mandatory = $true)]
    [version]$Version,
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory,
    [string]$BuildDirectory
)

$ErrorActionPreference = 'Stop'
if (!$BuildDirectory) { $BuildDirectory = Join-Path $PSScriptRoot 'build' }
if ($Version.Major -lt 1 -or $Version.Revision -ne 0 -or
    $Version.Major -gt 65535 -or $Version.Minor -gt 65535 -or $Version.Build -gt 65535) {
    throw 'La versión de Store debe tener cuatro componentes válidos y terminar en .0.'
}

$sdkBin = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
$makeAppx = Get-ChildItem -LiteralPath $sdkBin -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Join-Path $_.FullName 'x64/makeappx.exe' } |
    Where-Object { Test-Path -LiteralPath $_ } |
    Select-Object -First 1
if (!$makeAppx) { throw 'Falta MakeAppx del SDK de Windows.' }

$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$output = (New-Item -ItemType Directory -Path $OutputDirectory -Force).FullName
$staging = Join-Path $build ('msix-staging-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $staging | Out-Null
try {
    & cmake --install $build --config Release --prefix $staging
    if ($LASTEXITCODE -ne 0) { throw 'Falló la preparación de archivos de Whisk3D.' }
    $executable = Join-Path $staging 'whisk3d.exe'
    $pe = New-Object IO.BinaryReader ([IO.File]::OpenRead($executable))
    try {
        $pe.BaseStream.Position = 0x3c
        $pe.BaseStream.Position = $pe.ReadInt32()
        if ($pe.ReadUInt32() -ne 0x4550 -or $pe.ReadUInt16() -ne 0x8664) {
            throw 'El MSIX de Windows 10 requiere una compilación x64.'
        }
    } finally { $pe.Dispose() }

    Add-Type -AssemblyName System.Drawing
    $assets = (New-Item -ItemType Directory -Path (Join-Path $staging 'Assets')).FullName
    $logo = [Drawing.Image]::FromFile((Join-Path $staging 'res/Whisk3D.png'))
    try {
        foreach ($size in 44, 50, 150) {
            $bitmap = New-Object Drawing.Bitmap $size, $size
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            try {
                $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $scale = [Math]::Min($size / $logo.Width, $size / $logo.Height)
                $width = [int]($logo.Width * $scale)
                $height = [int]($logo.Height * $scale)
                $graphics.DrawImage($logo, [int](($size - $width) / 2), [int](($size - $height) / 2), $width, $height)
                $bitmap.Save((Join-Path $assets "Logo$size.png"), [Drawing.Imaging.ImageFormat]::Png)
            } finally {
                $graphics.Dispose()
                $bitmap.Dispose()
            }
        }
    } finally { $logo.Dispose() }

    $publisherXml = [Security.SecurityElement]::Escape($Publisher)
    $displayXml = [Security.SecurityElement]::Escape($PublisherDisplayName)
    $languageDirectory = Join-Path $staging 'res/languages'
    $languages = @('en-us') + @(Get-ChildItem -LiteralPath $languageDirectory -Filter '*.txt' -File |
        Where-Object { $_.BaseName -cmatch '^[a-z]{2}$' -and $_.BaseName -ne 'en' } |
        Sort-Object BaseName -Unique |
        ForEach-Object { if ($_.BaseName -eq 'pt') { 'pt-BR' } else { $_.BaseName } })
    $languageResources = ($languages | ForEach-Object { '    <Resource Language="{0}" />' -f $_ }) -join "`r`n"
    @"
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
         xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
         xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities"
         IgnorableNamespaces="uap rescap">
  <Identity Name="$IdentityName" Publisher="$publisherXml" Version="$Version" ProcessorArchitecture="x64" />
  <Properties>
    <DisplayName>Whisk3D</DisplayName>
    <PublisherDisplayName>$displayXml</PublisherDisplayName>
    <Logo>Assets\Logo50.png</Logo>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Desktop" MinVersion="10.0.17763.0" MaxVersionTested="10.0.26100.0" />
  </Dependencies>
  <Resources>
$languageResources
  </Resources>
  <Applications>
    <Application Id="Whisk3D" Executable="whisk3d.exe" EntryPoint="Windows.FullTrustApplication">
      <uap:VisualElements DisplayName="Whisk3D" Description="Whisk3D"
                          BackgroundColor="transparent" Square44x44Logo="Assets\Logo44.png"
                          Square150x150Logo="Assets\Logo150.png" />
      <Extensions>
        <uap:Extension Category="windows.fileTypeAssociation">
          <uap:FileTypeAssociation Name="whisk3d">
            <uap:SupportedFileTypes><uap:FileType>.w3d</uap:FileType></uap:SupportedFileTypes>
          </uap:FileTypeAssociation>
        </uap:Extension>
      </Extensions>
    </Application>
  </Applications>
  <Capabilities><rescap:Capability Name="runFullTrust" /></Capabilities>
</Package>
"@ | Set-Content -LiteralPath (Join-Path $staging 'AppxManifest.xml') -Encoding UTF8

    $package = Join-Path $output "Whisk3D-$Version-win10-x64.msix"
    & $makeAppx pack /d $staging /p $package /o
    if ($LASTEXITCODE -ne 0) { throw 'MakeAppx no pudo validar o empaquetar el MSIX.' }
    Get-Item -LiteralPath $package
} finally {
    $stagedPath = (Resolve-Path -LiteralPath $staging).Path
    if ($stagedPath.StartsWith($build.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
        Remove-Item -LiteralPath $stagedPath -Recurse -Force
    }
}
