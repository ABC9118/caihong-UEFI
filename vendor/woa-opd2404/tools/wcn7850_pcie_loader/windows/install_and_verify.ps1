<#
install_and_verify.ps1 - WCN7850 (17CB:1107) Windows-side install + verification helper
(OPD2404 / tb710wcn GICv3-MBI bridge + patched qcwlanhmt8380). ASCII only (PS 5.1 GBK-safe).

Layout expected on the Windows disk:
  C:\w\wcn_bridge\tb710wcn.sys, tb710wcn.inf        (from deinthoedoka/TB710FU-WOA drivers/tb710wcn)
  C:\w\qcwlan\qcwlanhmt8380.sys, qcwlanhmt8380.inf, ...
      (unpacked Qualcomm-Reference-Drivers 8380_CRD/200.0.57.0/qcwlanhmt8380.cab,
       patched with TB710FU-WOA drivers/tb710wcn/patch_qcwlan.py)

Run as Administrator, Windows testsigning ON. The UEFI loader must already have
powered PCIe0 and installed MCFG + WCN7850 SSDT (see ../README.md).

Optional: -ProfileXml <path to WLANProfile XML> -> netsh wlan add profile
          (profile with connectionMode=auto auto-associates; `netsh wlan connect`
           is blocked by the Win11 24H2 location gate on some builds).
#>
param(
    [string]$ProfileXml = '',
    [switch]$SkipInstall
)
$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'
$Out = 'C:\Users\Public'
$Log = Join-Path $Out 'wcn_verify.log'
"wcn verify start $(Get-Date -Format o)" | Set-Content $Log -Encoding UTF8
function L($m) { "$(Get-Date -Format o) $m" | Add-Content $Log -Encoding UTF8 }

function Dump-Pnp($tag) {
    L "=== PNP snapshot: $tag ==="
    $devs = Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'TBI0001|17CB&DEV_1107|17CB&DEV_0113|PNP0A08' }
    foreach ($d in $devs) {
        $pc = ''; $ps = ''
        try { $pc = (Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName 'DEVPKEY_Device_ProblemCode' -ErrorAction SilentlyContinue).Data } catch {}
        try { $ps = (Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName 'DEVPKEY_Device_ProblemStatus' -ErrorAction SilentlyContinue).Data } catch {}
        L ("  [{0}] {1} status={2} problem={3} pc={4} ps={5}" -f $tag, $d.FriendlyName, $d.Status, $d.Problem, $pc, $ps)
        L ("     InstanceId: " + $d.InstanceId)
    }
}

function Dump-Net($tag) {
    L "=== NET/WLAN snapshot: $tag ==="
    $ad = Get-NetAdapter -ErrorAction SilentlyContinue
    if ($ad) { foreach ($a in $ad) { L ("NetAdapter: " + $a.Name + " | " + $a.InterfaceDescription + " | " + $a.Status + " | " + $a.MacAddress) } } else { L 'Get-NetAdapter: none' }
    L '--- netsh wlan show interfaces ---'
    L ((netsh wlan show interfaces 2>&1) -join "`n")
    L '--- sc query qcwlan ---'
    L ((sc.exe query qcwlan 2>&1) -join "`n")
}

Dump-Pnp 'boot'
Dump-Net 'boot'

if (-not $SkipInstall) {
    # 1) test signing cert (reuse or create)
    $certSubject = 'CN=OPD2404 WoA Test Signing'
    $cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq $certSubject -and $_.HasPrivateKey } | Select-Object -First 1
    if (-not $cert) {
        $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $certSubject -CertStoreLocation Cert:\LocalMachine\My -NotAfter (Get-Date).AddYears(10)
    }
    $cerPath = 'C:\w\test_wcn.cer'
    Export-Certificate -Cert $cert -FilePath $cerPath -Force | Out-Null
    Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
    try { Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\LocalMachine\TrustedPublisher -ErrorAction Stop | Out-Null } catch {}

    # 2) sign + install interrupt bridge (ACPI\TBI0001)
    $WcnDst = 'C:\w\wcn_bridge'
    Remove-Item (Join-Path $WcnDst 'tb710wcn.cat') -Force -ErrorAction SilentlyContinue
    $s1 = Set-AuthenticodeSignature -FilePath (Join-Path $WcnDst 'tb710wcn.sys') -Certificate $cert -HashAlgorithm SHA256
    L "Sign tb710wcn.sys: $($s1.Status)"
    New-FileCatalog -Path $WcnDst -CatalogFilePath (Join-Path $WcnDst 'tb710wcn.cat') -CatalogVersion 2 | Out-Null
    $s2 = Set-AuthenticodeSignature -FilePath (Join-Path $WcnDst 'tb710wcn.cat') -Certificate $cert -HashAlgorithm SHA256
    L "Sign tb710wcn.cat: $($s2.Status)"
    $o1 = & pnputil.exe /add-driver (Join-Path $WcnDst 'tb710wcn.inf') /install 2>&1
    L "pnputil tb710wcn exit=$LASTEXITCODE : $($o1 -join ' | ')"

    # 3) sign + install patched qcwlan (PCI\VEN_17CB&DEV_1107)
    $QclDst = 'C:\w\qcwlan'
    $qclCat = Join-Path $QclDst 'qcwlanhmt8380.cat'
    if (Test-Path (Join-Path $QclDst 'qcwlanhmt8380.inf')) {
        Remove-Item $qclCat -Force -ErrorAction SilentlyContinue
        $s3 = Set-AuthenticodeSignature -FilePath (Join-Path $QclDst 'qcwlanhmt8380.sys') -Certificate $cert -HashAlgorithm SHA256
        L "Sign qcwlanhmt8380.sys: $($s3.Status)"
        New-FileCatalog -Path $QclDst -CatalogFilePath $qclCat -CatalogVersion 2 | Out-Null
        $s4 = Set-AuthenticodeSignature -FilePath $qclCat -Certificate $cert -HashAlgorithm SHA256
        L "Sign qcwlanhmt8380.cat: $($s4.Status)"
        $o2 = & pnputil.exe /add-driver (Join-Path $QclDst 'qcwlanhmt8380.inf') /install 2>&1
        L "pnputil qcwlan exit=$LASTEXITCODE : $($o2 -join ' | ')"
    } else {
        L 'C:\w\qcwlan\qcwlanhmt8380.inf missing'
    }
    Start-Sleep -Seconds 10
    Dump-Pnp 'after install'
    Dump-Net 'after install'
}

# 4) optional WLAN profile + wait for association
if ($ProfileXml -and (Test-Path $ProfileXml)) {
    $a = & netsh wlan add profile filename="$ProfileXml" user=all 2>&1
    L ("add profile rc=$LASTEXITCODE : " + ($a -join ' | '))
    $up = $false
    for ($i = 1; $i -le 30; $i++) {
        Start-Sleep -Seconds 3
        $na = Get-NetAdapter -Name 'WLAN' -ErrorAction SilentlyContinue
        if ($na -and [string]$na.Status -eq 'Up') { $up = $true; L ("WLAN Up at " + ($i * 3) + "s"); break }
    }
    L ("CONNECT_RESULT up=" + $up)
    L '--- ipconfig /all ---'
    L ((ipconfig /all 2>&1) -join "`n")
    L '--- netsh wlan show interfaces (final) ---'
    L ((netsh wlan show interfaces 2>&1) -join "`n")
    try {
        $gw = (Get-NetRoute -InterfaceAlias 'WLAN' -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Select-Object -First 1).NextHop
        if ($gw) {
            L ("gateway=" + $gw)
            L '--- ping gateway ---'
            L ((ping.exe -n 3 $gw 2>&1) -join "`n")
        }
    } catch {}
}

if (Test-Path 'C:\Windows\tb710wcn.log') {
    L '--- C:\Windows\tb710wcn.log ---'
    L ((Get-Content 'C:\Windows\tb710wcn.log' -ErrorAction SilentlyContinue) -join "`n")
}
L 'wcn verify done (log: C:\Users\Public\wcn_verify.log)'
