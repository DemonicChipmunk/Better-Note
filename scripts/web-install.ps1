<#
.SYNOPSIS
    Downloads the latest bnote.exe from GitHub and installs it for the current user.

.DESCRIPTION
    Downloads the newest bnote release from
    https://github.com/DemonicChipmunk/Better-Note/releases/latest/download/, copies
    bnote.exe to %LOCALAPPDATA%\Programs\bnote, and adds that folder to the user PATH.
    If bnote is already installed, the old program is first copied to bnote.exe.bak in
    that folder. If any bnote instance is running, the script asks for it to be closed
    and waits before replacing anything.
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
$exeBackup    = Join-Path $installDir 'bnote.exe.bak'

function Get-PathEntries {
    $value = [Environment]::GetEnvironmentVariable('Path', 'User')
    if (-not $value) { return @() }
    return @($value -split ';' | Where-Object { $_ -ne '' })
}

function Same-Folder([string]$a, [string]$b) {
    return $a.TrimEnd('\') -ieq $b.TrimEnd('\')
}

function Get-BnoteProcesses {
    return @(Get-Process -Name 'bnote' -ErrorAction SilentlyContinue)
}

# Replacing bnote.exe fails while a copy is running, so ask for every instance to be
# closed and check again until none is left (or the user cancels).
function Wait-ForBnoteToClose {
    while ($true) {
        $running = Get-BnoteProcesses
        if ($running.Count -eq 0) { return }

        Write-Host ''
        Write-Host "bnote is running ($($running.Count) instance(s)). Please close it:" -ForegroundColor Yellow
        foreach ($p in $running) {
            $where = if ($p.Path) { $p.Path } else { 'path unavailable' }
            Write-Host "  PID $($p.Id)  $where"
        }
        try {
            $answer = Read-Host 'Press Enter once they are closed to continue, or type Q to cancel'
        } catch {
            throw 'bnote is running and cannot be asked about it here. Close it and run the installer again.'
        }
        if ($answer -match '^\s*q') {
            throw 'Cancelled because bnote is still running. Nothing was installed.'
        }
    }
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

    # Only now, with a good download in hand, bother the user about running copies.
    Wait-ForBnoteToClose

    New-Item -ItemType Directory -Force -Path $installDir | Out-Null

    # Keep the old program so a bad update can be undone.
    $backedUp = $false
    if (Test-Path -LiteralPath $exeTarget) {
        Copy-Item -LiteralPath $exeTarget -Destination $exeBackup -Force
        $backedUp = $true
        Write-Host "Backed up the existing program to $exeBackup"
    }

    try {
        Copy-Item -LiteralPath $temp -Destination $exeTarget -Force
    } catch {
        if ($backedUp) {
            Copy-Item -LiteralPath $exeBackup -Destination $exeTarget -Force -ErrorAction SilentlyContinue
            Write-Warning 'The install failed, so the previous bnote.exe was put back.'
        }
        throw
    }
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
