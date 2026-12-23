# Shared sign+package step for stage3 KMDF ARM64 drivers (throwaway test certs).
# Extracted from .github/workflows/build-drivers.yml (three near-identical
# inline blocks). Behavior identical to the previous inline steps; only the
# sign-status log wording is unified to "<file> sign: <status>".
param(
  [Parameter(Mandatory = $true)][string]$OutDir,
  [Parameter(Mandatory = $true)][string]$CertSubject,
  [Parameter(Mandatory = $true)][string]$SignFiles,  # comma-separated, relative to OutDir
  [string]$Inf = '',                                  # if set, build+sign a catalog (sys+inf)
  [string]$ExtraCopy = ''                             # comma-separated, copied from CWD into OutDir
)
$ErrorActionPreference = 'Stop'

$sign = @($SignFiles -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
foreach ($f in $sign) {
  if (-not (Test-Path (Join-Path $OutDir $f))) { throw "$f not built" }
}

# Throwaway self-signed test cert (ephemeral CI runner; never ships)
$cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $CertSubject `
  -CertStoreLocation Cert:\CurrentUser\My -KeyUsage DigitalSignature -NotAfter (Get-Date).AddYears(3)

$base = [System.IO.Path]::GetFileNameWithoutExtension($sign[0])
Export-Certificate -Cert $cert -FilePath (Join-Path $OutDir "$base-test.cer") -Force | Out-Null

foreach ($f in $sign) {
  $sig = Set-AuthenticodeSignature -FilePath (Join-Path $OutDir $f) -Certificate $cert -HashAlgorithm SHA256
  Write-Host "$f sign: $($sig.Status)"
}

if ($Inf) {
  New-Item -ItemType Directory -Force pkg | Out-Null
  Copy-Item (Join-Path $OutDir $sign[0]), $Inf pkg\ -Force
  $cat = "pkg\$base.cat"
  New-FileCatalog -Path pkg -CatalogFilePath $cat -CatalogVersion 2
  Set-AuthenticodeSignature -FilePath $cat -Certificate $cert -HashAlgorithm SHA256 | Out-Null
  Copy-Item $cat (Join-Path $OutDir "$base.cat") -Force
}

if ($ExtraCopy) {
  $extra = @($ExtraCopy -split ',' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
  foreach ($f in $extra) {
    Copy-Item $f (Join-Path $OutDir (Split-Path $f -Leaf)) -Force
  }
}

Write-Host '--- out ---'
Get-ChildItem $OutDir
