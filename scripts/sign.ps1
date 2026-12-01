# Signs one or more files with Azure Artifact Signing (the account and profile of this repository's release environment).
# Used as the Inno Setup SignTool (setup + uninstaller, build.ps1 -Installer -Sign) and callable directly.
#
# Auth: whatever DefaultAzureCredential finds - in CI that's the Azure CLI session from azure/login.
# Config (env): SIGNING_ENDPOINT, SIGNING_ACCOUNT_NAME, CERTIFICATE_PROFILE_NAME.
#
# The ArtifactSigning module is pinned. "sign.ps1 -EnsureModule" installs that version from the PowerShell Gallery if it
# is missing and prints where it is; release.yml runs it BEFORE the Azure login. Signing never installs anything: it
# refuses to run without the pinned module, so nothing is downloaded while a signing session exists.
[CmdletBinding(DefaultParameterSetName = 'Sign')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Sign', ValueFromRemainingArguments)][string[]] $Files,
    [Parameter(Mandatory, ParameterSetName = 'Ensure')][switch] $EnsureModule
)

$ErrorActionPreference = 'Stop'
$moduleVersion = '0.1.8'   # keep in sync with azure/artifact-signing-action

function Get-PinnedModule {
    Get-Module -ListAvailable ArtifactSigning | Where-Object Version -eq ([version]$moduleVersion) | Select-Object -First 1
}

if ($EnsureModule) {
    if (-not (Get-PinnedModule)) {
        Install-Module ArtifactSigning -RequiredVersion $moduleVersion -Force -Repository PSGallery -Scope CurrentUser
    }
    $m = Get-PinnedModule
    if (-not $m) { throw "ArtifactSigning $moduleVersion is still not available." }
    "ArtifactSigning $($m.Version) at $($m.ModuleBase)"
    exit 0
}

foreach ($name in 'SIGNING_ACCOUNT_NAME', 'CERTIFICATE_PROFILE_NAME') {
    if (-not [Environment]::GetEnvironmentVariable($name)) { throw "$name is not set." }
}
$endpoint = if ($env:SIGNING_ENDPOINT) { $env:SIGNING_ENDPOINT } else { 'https://wus2.codesigning.azure.net/' }

if (-not (Get-PinnedModule)) {
    throw "ArtifactSigning $moduleVersion is not installed: run scripts\sign.ps1 -EnsureModule first (before any Azure login)."
}
Import-Module ArtifactSigning -RequiredVersion $moduleVersion

# Inno Setup hands over temp files such as "uninst.e32.tmp". Sign copies with a .exe extension
# so the signing tooling recognizes them as PE files, then copy the signed bytes back.
$work = Join-Path ([IO.Path]::GetTempPath()) ("sign-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
$map = [ordered]@{}
foreach ($f in $Files) {
    $full = (Resolve-Path -LiteralPath $f).Path
    $ext = [IO.Path]::GetExtension($full).ToLowerInvariant()
    $target = if ($ext -in '.exe', '.dll') { $full } else {
        $copy = Join-Path $work ("{0}-{1}.exe" -f $map.Count, [IO.Path]::GetFileNameWithoutExtension($full))
        Copy-Item -LiteralPath $full -Destination $copy
        $copy
    }
    $map[$full] = $target
}
"Signing: $($map.Keys -join ', ')"

# Splat like azure/artifact-signing-action does. Credential selection is left at the default chain,
# which picks up the Azure CLI session from azure/login.
$params = @{
    Endpoint               = $endpoint
    CodeSigningAccountName = $env:SIGNING_ACCOUNT_NAME
    CertificateProfileName = $env:CERTIFICATE_PROFILE_NAME
    Files                  = ($map.Values -join ',')
    FileDigest             = 'SHA256'
    TimestampRfc3161       = 'http://timestamp.acs.microsoft.com'
    TimestampDigest        = 'SHA256'
}
Invoke-ArtifactSigning @params

foreach ($entry in $map.GetEnumerator()) {
    $sig = Get-AuthenticodeSignature -LiteralPath $entry.Value
    if ($sig.Status -ne 'Valid') { throw "Signature on '$($entry.Key)' is $($sig.Status): $($sig.StatusMessage)" }
    if ($entry.Value -ne $entry.Key) { Copy-Item -LiteralPath $entry.Value -Destination $entry.Key -Force }
    "Signed: $($entry.Key) ($($sig.SignerCertificate.Subject))"
}
Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
