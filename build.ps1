#Requires -Version 7
<#
.SYNOPSIS
  Configure and build cctrack with Ninja and x64 MSVC, optionally run the tests, build the setup program and
  package the zip.
.DESCRIPTION
  -Version X.Y.Z (default 0.0.0) is stamped into both executables (VERSIONINFO X.Y.Z.0) and the setup.
  -Test runs the tests after the build.
  -Installer builds build\installer\cctrack-<version>-setup.exe from installer\cctrack.iss with Inno Setup 7
    or 6; in CI with the pinned version that scripts\ensure-inno.ps1 checks (or installs) and names in
    CCTRACK_ISCC and CCTRACK_INNO_VERSION (the script refuses another compiler version).
  -Sign (with -Installer) has ISCC sign the setup and its uninstaller through scripts\sign.ps1 (Azure Artifact
    Signing; needs an Azure login and SIGNING_ACCOUNT_NAME / CERTIFICATE_PROFILE_NAME).
  -Package stages build\package\cctrack-<version>-windows-x64\ (cctrack.exe, cctrack-line.exe, README.md,
    LICENSE, THIRD-PARTY-NOTICES.md), zips those files as build\package\cctrack-<version>-windows-x64.zip and
    writes build\package\SHA256SUMS for the zip and, when it exists, the setup of that version.
  -MacZip <path> (with -Package) copies cctrack-<version>-macos.zip, as build.sh -Package makes it, into
    build\package\ and lists it in SHA256SUMS too (the release workflow builds it on macOS).
  -NoBuild skips configure, build and tests and uses the executables already in build\ (the release workflow
    signs them between the build and the packaging).
  -Installer and -Package refuse an executable whose file version is not <version>.0.
.EXAMPLE
  .\build.ps1 -Test
  .\build.ps1 -Version 1.2.3 -Test -Installer -Package
  .\build.ps1 -NoBuild -Version 1.2.3 -Installer -Sign -Package
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [string]$Version = '0.0.0',
    [switch]$Test,
    [switch]$Installer,
    [switch]$Sign,
    [switch]$Package,
    [string]$MacZip,
    [switch]$NoBuild
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repo = $PSScriptRoot
$buildPath = Join-Path $repo 'build'
$setup = Join-Path $buildPath "installer\cctrack-$Version-setup.exe"

function Invoke-Checked([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $exe -Leaf) failed with exit code $LASTEXITCODE" }
}

# The two shipped executables, which must be there and carry this version.
function Get-Executables {
    foreach ($name in 'cctrack.exe', 'cctrack-line.exe') {
        $exe = Join-Path $buildPath $name
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "$exe is missing." }
        $found = (Get-Item -LiteralPath $exe).VersionInfo.FileVersion
        if ($found -ne "$Version.0") { throw "$exe has file version '$found', not $Version.0: build it with -Version $Version." }
        $exe
    }
}

# The MSVC environment is imported into this process for the build only; the caller's environment is restored
# afterwards so repeated runs do not grow PATH.
$savedEnv = @{}
Get-ChildItem env: | ForEach-Object { $savedEnv[$_.Name] = $_.Value }

try {
    # X.Y.Z, each part 0..65535 (a VERSIONINFO field is 16 bits), no leading zeros.
    if ($Version -notmatch '^(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})$' -or
        @($Version.Split('.') | Where-Object { [int]$_ -gt 65535 }).Count -gt 0) {
        throw "-Version must be X.Y.Z (three non-negative integers up to 65535), got '$Version'."
    }
    if ($NoBuild -and $Test) { throw '-NoBuild skips the build and the tests; it does not take -Test.' }
    if ($Sign -and -not $Installer) { throw '-Sign signs the setup program; it needs -Installer.' }
    if ($MacZip) {
        if (-not $Package) { throw '-MacZip adds the macOS zip to the package; it needs -Package.' }
        if ((Split-Path $MacZip -Leaf) -cne "cctrack-$Version-macos.zip") { throw "-MacZip must name cctrack-$Version-macos.zip, got '$MacZip'." }
        if (-not (Test-Path -LiteralPath $MacZip -PathType Leaf)) { throw "$MacZip is missing." }
        $MacZip = (Resolve-Path -LiteralPath $MacZip).Path
        if ($MacZip.StartsWith((Join-Path $buildPath 'package') + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
            throw "-MacZip must not be in build\package, which -Package empties first."
        }
    }

    if (-not $NoBuild) {
        $env:VSCMD_SKIP_SENDTELEMETRY = '1'
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        $vs = @(& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath)
        if ($LASTEXITCODE -ne 0 -or $vs.Count -eq 0 -or -not $vs[0]) { throw 'Visual Studio with the x64 C++ tools was not found.' }
        $vcvars = Join-Path $vs[0] 'VC\Auxiliary\Build\vcvars64.bat'
        $env:PATH = "$(Split-Path $vswhere);$env:PATH"  # vcvars64.bat calls vswhere.exe itself
        $lines = & cmd.exe /d /c "`"$vcvars`" >nul && set"
        if ($LASTEXITCODE -ne 0) { throw "vcvars64.bat failed with exit code $LASTEXITCODE" }
        foreach ($line in $lines) {
            if ($line -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] }
        }

        $cmake = (Get-Command cmake.exe).Source
        $ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
        Invoke-Checked $cmake @('-S', $repo, '-B', $buildPath, '-G', 'Ninja', "-DCMAKE_BUILD_TYPE=$Config",
            '-DCMAKE_C_COMPILER=cl.exe', '-DCMAKE_CXX_COMPILER=cl.exe', "-DCCTRACK_VERSION=$Version")
        Invoke-Checked $cmake @('--build', $buildPath)
        if ($Test) { Invoke-Checked $ctest @('--test-dir', $buildPath, '--output-on-failure') }
    }

    if ($Installer) {
        $null = Get-Executables
        # CI: the pinned compiler scripts\ensure-inno.ps1 checked and named. Elsewhere: the first one found.
        if ($env:CCTRACK_ISCC) {
            $iscc = $env:CCTRACK_ISCC
            if (-not (Test-Path -LiteralPath $iscc)) { throw "CCTRACK_ISCC names $iscc, which does not exist." }
        }
        else {
            $iscc = @("$env:ProgramFiles\Inno Setup 7\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
                      "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
            if (-not $iscc) { throw 'Inno Setup (ISCC.exe) was not found: install Inno Setup 7 or 6 (scripts\ensure-inno.ps1).' }
        }
        "ISCC: $iscc"
        if (Test-Path -LiteralPath $setup) { Remove-Item -LiteralPath $setup -Force }
        $isccArgs = @("/DAppVersion=$Version", "/DBinDir=$buildPath")
        if ($env:CCTRACK_INNO_VERSION) { $isccArgs += "/DRequireInnoVersion=$env:CCTRACK_INNO_VERSION" }
        if ($Sign) {
            $pwsh = (Get-Process -Id $PID).Path
            # Inno replaces $f with the quoted file path and $q with a quote.
            $isccArgs += '/DSIGN', "/Sartifactsigning=`$q$pwsh`$q -NoProfile -File `$q$repo\scripts\sign.ps1`$q `$f"
        }
        else {
            $isccArgs += '/Q'
        }
        Invoke-Checked $iscc ($isccArgs + (Join-Path $repo 'installer\cctrack.iss'))
        Get-Item -LiteralPath $setup
    }

    if ($Package) {
        $name = "cctrack-$Version-windows-x64"
        $packagePath = Join-Path $buildPath 'package'
        $stage = Join-Path $packagePath $name
        $zip = Join-Path $packagePath "$name.zip"
        $files = @(Get-Executables) + @('README.md', 'LICENSE', 'THIRD-PARTY-NOTICES.md' | ForEach-Object { Join-Path $repo $_ })
        foreach ($f in $files) {
            if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { throw "$f is missing." }
        }
        if (Test-Path -LiteralPath $packagePath) { Remove-Item -LiteralPath $packagePath -Recurse -Force }
        New-Item -ItemType Directory -Force $stage | Out-Null
        foreach ($f in $files) { Copy-Item -LiteralPath $f -Destination $stage }
        Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $stage -File | ForEach-Object FullName) -DestinationPath $zip
        # "<sha256>  <name>" per released file, as sha256sum writes and checks it.
        $released = @($zip) + @($setup | Where-Object { Test-Path -LiteralPath $_ })
        if ($MacZip) {
            $released += Copy-Item -LiteralPath $MacZip -Destination $packagePath -PassThru | ForEach-Object FullName
        }
        $sums = $released | ForEach-Object { "$((Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash.ToLowerInvariant())  $(Split-Path $_ -Leaf)" }
        [IO.File]::WriteAllText((Join-Path $packagePath 'SHA256SUMS'), ($sums -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
        Get-Item -LiteralPath $zip
    }
}
finally {
    Get-ChildItem env: | Where-Object { -not $savedEnv.ContainsKey($_.Name) } | ForEach-Object { Remove-Item -LiteralPath "env:$($_.Name)" }
    foreach ($name in $savedEnv.Keys) { Set-Item -LiteralPath "env:$name" -Value $savedEnv[$name] }
}
