<#
.SYNOPSIS
    Downloads the latest bnote.exe from GitHub and installs it for the current user.

.DESCRIPTION
    Downloads the newest bnote release from
    https://github.com/DemonicChipmunk/Better-Note/releases/latest/download/, copies
    bnote.exe to %LOCALAPPDATA%\Programs\bnote, and adds that folder to the user PATH.
    No administrator rights are needed. Open a new terminal afterwards so the PATH change
    is picked up.

    Run it straight from the web with:
        irm https://raw.githubusercontent.com/DemonicChipmunk/Better-Note/master/scripts/web-install.ps1 | iex

.PARAMETER NoPath
    Install the program without changing the user PATH.

.EXAMPLE
    .\scripts\web-install.ps1
.EXAMPLE
    .\scripts\web-install.ps1 -NoPath
#>
param(
    [switch]$NoPath
)

$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$downloadBase = 'https://github.com/DemonicChipmunk/Better-Note/releases/latest/download/'
$releaseApi   = 'https://api.github.com/repos/DemonicChipmunk/Better-Note/releases/latest'
$installDir   = Join-Path $env:LOCALAPPDATA 'Programs\bnote'
$exeTarget    = Join-Path $installDir 'bnote.exe'

function Get-PathEntries {
    $value = [Environment]::GetEnvironmentVariable('Path', 'User')
    if (-not $value) { return @() }
    return @($value -split ';' | Where-Object { $_ -ne '' })
}

function Same-Folder([string]$a, [string]$b) {
    return $a.TrimEnd('\') -ieq $b.TrimEnd('\')
}

# The release names its file with the version (for example bnote-0.1.2.exe), so the
# name is looked up from the latest release rather than guessed.
$release = Invoke-RestMethod -Uri $releaseApi -Headers @{ 'User-Agent' = 'bnote-web-install' }
$asset = @($release.assets | Where-Object { $_.name -match '^bnote[-.].*\.exe$' })
if ($asset.Count -ne 1) {
    throw "Expected one bnote .exe in release $($release.tag_name), found $($asset.Count)."
}
$downloadUrl = $downloadBase + $asset[0].name

$temp = Join-Path $env:TEMP ("bnote-download-" + [guid]::NewGuid().ToString('N') + '.exe')
try {
    Write-Host "Downloading $($asset[0].name) ($($release.tag_name))..."
    Invoke-WebRequest -Uri $downloadUrl -OutFile $temp -UseBasicParsing

    # A Windows program starts with the bytes 'MZ'. Refuse anything else.
    $header = [System.IO.File]::ReadAllBytes($temp) | Select-Object -First 2
    if (-not ($header.Count -eq 2 -and $header[0] -eq 0x4D -and $header[1] -eq 0x5A)) {
        throw 'The download is not a Windows program. Nothing was installed.'
    }
    $version = (& $temp --version) 2>$null
    if ($LASTEXITCODE -ne 0 -or $version -notmatch '^bnote ') {
        throw 'The download did not run as bnote. Nothing was installed.'
    }

    New-Item -ItemType Directory -Force -Path $installDir | Out-Null
    Copy-Item -Path $temp -Destination $exeTarget -Force
} finally {
    Remove-Item -Path $temp -Force -ErrorAction SilentlyContinue
}

if ($NoPath) {
    $pathNote = 'user PATH not changed (-NoPath)'
} else {
    $entries = @(Get-PathEntries)
    if (-not ($entries | Where-Object { Same-Folder $_ $installDir })) {
        [Environment]::SetEnvironmentVariable('Path', (@($entries + $installDir) -join ';'), 'User')
        $pathNote = 'added to the user PATH'
    } else {
        $pathNote = 'already on the user PATH'
    }
}

Write-Host "Installed $exeTarget ($pathNote)."
Write-Host 'Open a new terminal and run: bnote --help'
