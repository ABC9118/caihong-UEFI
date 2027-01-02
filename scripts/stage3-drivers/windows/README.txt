caihong win-drivers pack - 2027-01-02
======================================

Unattended, manifest-driven driver injection for Windows 11 ARM64.

  manifest.json            <- what to install (id / version / files / verify nodes)
  inject-drivers.ps1       <- the injector (reads manifest.json; -Auto = no UI)
  inject-drivers.cmd       <- double-click wrapper: runs it, shows summary, pauses
  install-drivers.cmd      <- double-click wrapper for the manual script, pauses
  install-drivers.ps1      <- manual/interactive fallback (no manifest needed)
  trigger-setup-complete.cmd   copy to C:\Windows\Setup\Scripts\SetupComplete.cmd
  trigger-runonce.cmd          arm RunOnce (next logon)
  trigger-schtask.cmd          SYSTEM scheduled task at boot (long-term trigger)

  touch\   caihongtouch v1.4.0.38 (sys/inf/cat + cert)
  wifi\    tb710wcn bridge + qcwlanhmt8380 + cert
  gpu\kmd  Adreno750 KMD (0001-0011) + cert
  gpu\umd  arm64 + x86 UMDs (d3d11/d3d12/ogl/vulkan) + freedreno ICD json
  gpu\firmware  gmu_gen70900.bin / gen70900_zap.mbn / gen70900_sqe.fw
  probes\  5 GPU probe exes

How the Android app uses it
---------------------------
1. Offline (Windows volume not mounted by Windows): copy this whole folder to
   \Windows\caihong\win-drivers\ and write \Windows\Setup\Scripts\SetupComplete.cmd
   (contents of trigger-setup-complete.cmd). First boot installs everything and
   registers the SYSTEM onstart task "caihong-drivers".
2. Later driver updates: replace the package folder / bump its "version" in
   manifest.json (or drop a file named force.flag next to manifest.json) ->
   the next boot's task re-applies only what changed and re-verifies.
3. Read the outcome from \Windows\caihong\inject-result.json + inject.log.

State files (Windows side): C:\Windows\caihong\inject-state.json / inject.log /
inject-result.json.

Notes: test-signed drivers need testsigning ON (script sets it if missing, a
reboot is then needed); Wi-Fi also needs the ESP PcieWifiLoader chain (ACPI\TBI0001).
