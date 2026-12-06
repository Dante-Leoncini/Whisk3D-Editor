param(
    [ValidateRange(1, 32)]
    [int]$Jobs = 5
)

$ErrorActionPreference = 'Stop'
$sdkRoot = if ($env:EPOCROOT) { $env:EPOCROOT } else { '\' }
$previousSdkRoot = $env:EPOCROOT
$env:EPOCROOT = $sdkRoot

try {
    Push-Location (Join-Path $PSScriptRoot 'group')
    try {
        $versionSource = Get-Item -LiteralPath '../../../libs/Whisk3DCore/config/w3dVersion.cpp'
        # SBS reuses object files across dates. Recompile this unit so __DATE__ and __TIME__ describe this build.
        $versionSource.LastWriteTimeUtc = [DateTime]::UtcNow
        sbs -c armv5_urel -j $Jobs --mo=TALON_TIMEOUT=1800000
        if ($LASTEXITCODE -ne 0) { throw "SBS terminó con código $LASTEXITCODE." }
    } finally {
        Pop-Location
    }
} finally {
    $env:EPOCROOT = $previousSdkRoot
}
