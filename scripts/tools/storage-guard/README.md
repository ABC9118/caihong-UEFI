# storage-guard (A6 / anti-brick gate)

`check-storage-baseline.bat` - read-only. Pulls the first 34 and last 33 sectors of every
UFS LUN (`sda..sdf`) from inside Android and compares them with the stored backups.
It writes nothing to the device.

* Purpose: the known fatal failure mode is a full Windows install rewriting GPT on the
  Android LUNs (documented rm9 accident, `docs/boot-routes-comparison.md:117`), which
  forced EDL recovery. This gate makes that detectable *before* it is unrecoverable.
* Backups of record: `scripts/stage0-backup/01-fastboot-backup-critical.bat` and the
  existing untracked set `回滚/sda-gpt-backup-20261220/` (workspace, outside repos). Copy those `.img`
  files next to this script as `<lun>-head.img` / `<lun>-tail.img` so the comparison has
  a reference.
* Exit code 0 = GATE PASS, non-zero = do not boot a full Windows install yet.

## Known limits (do not treat as protection)

1. `ScsiDisk: IsWriteProtected() fails (Device Error)` in the boot log means this UFS
   refuses the MODE SENSE write-protect query, so the usual "set LUN read-only" trick is
   not available on caihong. Real protection must come from a Windows-side filter or
   GPT/sector restore, not from SCSI WP bits.
2. A GPT backup does not protect `userdata` content; the first Windows boot must be
   attended and must not be allowed to auto-extend/format unknown partitions.
3. Recovery path prerequisites (9008/EDL, `misc`/fastboot, long-press power) must be
   verified before any unattended run - see `docs/stage3-install-boot-plan.md`.
