# Makes sure the pinned Inno Setup compiler is available for build.ps1 -Installer, and names it.
# installer\cctrackw.iss builds with Inno Setup 6.4 or later, also 7; CI builds with exactly the pinned
# version, whatever the runner image ships. ISCC.exe carries no file version, so the installed version is read from
# Inno Setup's own uninstall entry (DisplayVersion, both registry views, read-only): an installation of the pinned
# version is used; otherwise choco installs it (choco checks the download against the package's checksum) and it is
# looked up again. In GitHub Actions, CCTRACKW_ISCC (its ISCC.exe) and CCTRACKW_INNO_VERSION go to GITHUB_ENV: build.ps1
# then uses that ISCC.exe and passes the version to the script, which stops the build when the compiler's own version
# (ISPP's Ver) is another one.
param([string]$Version = '6.5.4')

$ErrorActionPreference = 'Stop'

# The ISCC.exe of an installed Inno Setup whose DisplayVersion is $Version, or $null; every installation is listed.
function Find-PinnedIscc {
    $found = $null
    foreach ($root in 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
                      'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall') {
        foreach ($name in 'Inno Setup 7_is1', 'Inno Setup 6_is1') {
            $entry = Get-ItemProperty -LiteralPath "$root\$name" -ErrorAction SilentlyContinue
            if (-not $entry -or -not $entry.InstallLocation) { continue }
            $iscc = Join-Path $entry.InstallLocation 'ISCC.exe'
            Write-Host "Found Inno Setup $($entry.DisplayVersion) at $($entry.InstallLocation)"
            if (-not $found -and $entry.DisplayVersion -eq $Version -and (Test-Path -LiteralPath $iscc)) { $found = $iscc }
        }
    }
    return $found
}

$iscc = Find-PinnedIscc
if (-not $iscc) {
    Write-Host "Installing Inno Setup $Version (the pinned version)."
    choco install innosetup --version=$Version --allow-downgrade --force -y --no-progress
    if ($LASTEXITCODE) { throw "choco install innosetup --version=$Version failed ($LASTEXITCODE)" }
    $iscc = Find-PinnedIscc
}
if (-not $iscc) { throw "Inno Setup $Version is still not available." }
Write-Host "Using $iscc (Inno Setup $Version)"
if ($env:GITHUB_ENV) {
    "CCTRACKW_ISCC=$iscc", "CCTRACKW_INNO_VERSION=$Version" | Out-File -FilePath $env:GITHUB_ENV -Append -Encoding utf8
}
