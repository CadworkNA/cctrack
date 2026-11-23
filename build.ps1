#Requires -Version 7
<#
.SYNOPSIS
  Configure and build cctrackw with Ninja and x64 MSVC, optionally run the tests and package the zip.
.DESCRIPTION
  -Version X.Y.Z (default 0.0.0) is stamped into both executables (VERSIONINFO X.Y.Z.0).
  -Test runs the tests after the build.
  -Package stages build\package\cctrackw-<version>-windows-x64\ (cctrackw.exe, cctrackw-line.exe, README.md,
    LICENSE, THIRD-PARTY-NOTICES.md), zips those files as build\package\cctrackw-<version>-windows-x64.zip and
    writes build\package\SHA256SUMS. It refuses an executable whose file version is not <version>.0.
  -NoBuild skips configure, build and tests and uses the executables already in build\ (the release workflow
    signs them between the build and the packaging).
.EXAMPLE
  .\build.ps1 -Test
  .\build.ps1 -Version 1.2.3 -Test -Package
  .\build.ps1 -NoBuild -Version 1.2.3 -Package
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [string]$Version = '0.0.0',
    [switch]$Test,
    [switch]$Package,
    [switch]$NoBuild
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repo = $PSScriptRoot
$buildPath = Join-Path $repo 'build'

function Invoke-Checked([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $exe -Leaf) failed with exit code $LASTEXITCODE" }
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
            '-DCMAKE_C_COMPILER=cl.exe', '-DCMAKE_CXX_COMPILER=cl.exe', "-DCCTRACKW_VERSION=$Version")
        Invoke-Checked $cmake @('--build', $buildPath)
        if ($Test) { Invoke-Checked $ctest @('--test-dir', $buildPath, '--output-on-failure') }
    }

    if ($Package) {
        $name = "cctrackw-$Version-windows-x64"
        $packagePath = Join-Path $buildPath 'package'
        $stage = Join-Path $packagePath $name
        $zip = Join-Path $packagePath "$name.zip"
        $files = @('build\cctrackw.exe', 'build\cctrackw-line.exe', 'README.md', 'LICENSE', 'THIRD-PARTY-NOTICES.md') |
            ForEach-Object { Join-Path $repo $_ }
        foreach ($f in $files) {
            if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { throw "$f is missing." }
            if ($f -like '*.exe' -and (Get-Item -LiteralPath $f).VersionInfo.FileVersion -ne "$Version.0") {
                throw "$f has file version '$((Get-Item -LiteralPath $f).VersionInfo.FileVersion)', not $Version.0: build it with -Version $Version."
            }
        }
        if (Test-Path -LiteralPath $packagePath) { Remove-Item -LiteralPath $packagePath -Recurse -Force }
        New-Item -ItemType Directory -Force $stage | Out-Null
        foreach ($f in $files) { Copy-Item -LiteralPath $f -Destination $stage }
        Compress-Archive -LiteralPath @(Get-ChildItem -LiteralPath $stage -File | ForEach-Object FullName) -DestinationPath $zip
        $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
        [IO.File]::WriteAllText((Join-Path $packagePath 'SHA256SUMS'), "$hash  $name.zip`n", [Text.UTF8Encoding]::new($false))
        Get-Item -LiteralPath $zip
    }
}
finally {
    Get-ChildItem env: | Where-Object { -not $savedEnv.ContainsKey($_.Name) } | ForEach-Object { Remove-Item -LiteralPath "env:$($_.Name)" }
    foreach ($name in $savedEnv.Keys) { Set-Item -LiteralPath "env:$name" -Value $savedEnv[$name] }
}
