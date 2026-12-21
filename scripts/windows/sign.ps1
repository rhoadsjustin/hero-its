# Signs the game's own .exe and .dll files with Azure Artifact Signing, then checks the signatures.
# Needs: winget install -e --id Microsoft.Azure.ArtifactSigningClientTools ; az login
# Account details come from parameters or the environment. Never commit them: this repo is public.
# Usage: scripts\windows\sign.ps1 -PackageDir Saved\Packages\Shipping\Windows
param(
    [Parameter(Mandatory)] [string]$PackageDir,
    [string]$Endpoint = $env:ARTIFACT_SIGNING_ENDPOINT, # must match the account's region, e.g. https://eus.codesigning.azure.net
    [string]$Account = $env:ARTIFACT_SIGNING_ACCOUNT,
    [string]$CertProfile = $env:ARTIFACT_SIGNING_PROFILE,
    [string]$SignTool = $env:SIGNTOOL_PATH,
    [string]$Dlib = $env:ARTIFACT_SIGNING_DLIB
)
$ErrorActionPreference = 'Stop'
foreach ($Name in 'Endpoint', 'Account', 'CertProfile') {
    if (-not (Get-Variable $Name -ValueOnly)) { throw "Missing -$Name (or its ARTIFACT_SIGNING_* variable)" }
}
if (-not $SignTool) {
    $SignTool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" -ErrorAction SilentlyContinue |
        Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1 -ExpandProperty FullName
}
if (-not $Dlib) {
    $Dlib = Get-ChildItem "$env:LOCALAPPDATA\Microsoft", $env:ProgramFiles, ${env:ProgramFiles(x86)} -Recurse `
        -Filter 'Azure.CodeSigning.Dlib.dll' -ErrorAction SilentlyContinue |
        Where-Object FullName -NotMatch '\\x86\\' | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $SignTool) { throw 'signtool.exe not found. Install the Windows SDK, or pass -SignTool.' }
if (-not $Dlib) { throw 'Azure.CodeSigning.Dlib.dll not found. Install the Artifact Signing client tools, or pass -Dlib.' }

# Leave files that already carry a valid signature (Microsoft and other vendors' DLLs) alone.
$Files = Get-ChildItem $PackageDir -Recurse -Include *.exe, *.dll |
    Where-Object { (Get-AuthenticodeSignature $_.FullName).Status -ne 'Valid' }
if (-not $Files) { Write-Host 'Nothing to sign.'; exit 0 }

$Metadata = New-TemporaryFile
try {
    $Json = @{ Endpoint = $Endpoint; CodeSigningAccountName = $Account; CertificateProfileName = $CertProfile } | ConvertTo-Json
    [IO.File]::WriteAllText($Metadata.FullName, $Json) # no byte-order mark
    foreach ($File in $Files) {
        # The certificates last three days, so the timestamp is what keeps the signature valid.
        & $SignTool sign /v /fd SHA256 /tr 'http://timestamp.acs.microsoft.com' /td SHA256 `
            /dlib $Dlib /dmdf $Metadata.FullName $File.FullName
        if ($LASTEXITCODE -ne 0) { throw "Signing failed: $($File.FullName)" }
        & $SignTool verify /pa $File.FullName
        if ($LASTEXITCODE -ne 0) { throw "Signature check failed: $($File.FullName)" }
    }
} finally { Remove-Item $Metadata }
Write-Host "Signed $(@($Files).Count) files."
