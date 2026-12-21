# Stage 4 — GPU (Adreno 750) bring-up prep

Offline preparation for the QCOM8075 (GPU + display) bring-up. Nothing here is enabled
in the boot image; it pre-authoring + CI-validating so activation later is wiring, not
design. Staged ACPI node: `acpi/asl/SSDT_gpu.asl` (compiled by `build-acpi`).

## 1. Real hardware facts (caihong live DT, archived)

| Item | Value | Source DT node |
|---|---|---|
| GPU model | **Adreno 750 v2** (`qcom,adreno-gpu-gen7-9-1`) | `soc/qcom,kgsl-3d0@3d00000` |
| GPU core reg | `0x03D00000 / 0x00040000` | `qcom,kgsl-3d0` reg[0] |
| GPU 3D IRQ | GIC SPI **300** (0x12C), level-high (`kgsl_3d0_irq`) | `qcom,kgsl-3d0` interrupts |
| GPU clocks | via **GCC** phandle 0x2C (ids 0x25/0x26 …) | `qcom,kgsl-3d0` clocks |
| GPU SMMU | `qcom,qsmmu-v500` + `qcom,adreno-smmu` | `soc/kgsl-smmu@3da0000` |
| GPU SMMU reg | `0x03DA0000 / 0x00040000` + TCU `0x03DE6000 / 0x4000` | kgsl-smmu reg |
| GPU SMMU QTB | `gpu_qtb@3de8000`, stream range **0x0000–0x03ff** | kgsl-smmu child |
| GPU context banks | gfx3d_user=**0**, gfx3d_lpac=**1**, gfx3d_secure=**2** | `qcom,kgsl-iommu@3da0000/*` |
| Display (MDSS/SDE) | `qcom,sde-kms`, reg `0x0AE00000 / 0x00840000`, IRQ **83** | `soc/qcom,mdss_mdp@ae00000` |
| Apps SMMU (QSMU) | `qcom,qsmmu-v500`, reg `0x15000000 / 0x1000000`, 97 IRQs | `soc/apps-smmu@15000000` |

> **Correction vs earlier notes:** the GPU is **Adreno 750** (8 Gen 3 / SM8650), not 740.
> This matters for the Windows driver package you eventually install.

## 2. The real wall = ACPI IORT (SMMU stream mapping)

The QCOM8075 GPU driver translates DMA through the GPU SMMU. On Windows/ACPI that
mapping comes **only** from the **IORT table** (not the device `_CRS`). If the GPU SMMU
streams are not in the IORT, the first GPU DMA faults and the device won't start
(Code 10 / fault). Full candidate table already exists:
`acpi/candidates/iort-candidate-fields.csv` (rows `SMMU[gpu]`, `SMMU[apps]`).

Open gates before the IORT is trustworthy:
- `qcom,qsmmu-v500` must be expressible as a standard IORT SMMUv3 node, or needs a
  Qualcomm vendor mapping — **asserted by none of our sources**; must be confirmed from a
  real SM8650 Windows IORT dump (reference Lenovo/rm9) before committing values.
- GPU SMMU is a **separate** instance from Apps SMMU; the first minimal IORT does NOT
  merge them. GPU node must reference the kgsl-smmu base + stream range 0x0000-0x03ff
  + named-component streams 0/1/2 for the GPU device.

## 3. Dependency chain (from Lenovo QCOM8075 `_DEP`)

GPU needs these devices enumerated + started FIRST:
```
GPU0._DEP = { CLKC, PEP0, QSMU, GIO0, SPMI.PVE8.GPIO, IC10.BL00 }
```
Meaning for caihong:
- **CLKC (QCOM8050)** — GCC clock provider. Already authored in SSDT_input.asl.
- **GIO0 (QCOM8055)** — TLMM, for GPU power/reset GPIOs. Already in SSDT_input.asl.
- **QSMU (apps-smmu)** — Apps SMMU; the IORT node. NOT yet in any table.
- **PEP0** — Qualcomm Peripheral Power-domain provider (`_HID` TBD from reference).
- **SPMI.PVE8.GPIO** — PMIC regulator: GPU gfx rail enable (TB321FU used GPIO 0x07).
- **IC10.BL00** — backlight (display path; needed only for actual pixels, not 3D init).

## 4. Driver source situation (Adreno 750 on Windows)

- No public Qualcomm Adreno-750 Windows driver. WoA "Lanai" packages are stubs.
- Most promising source: the **Lenovo TB321FU FFU** (same SoC) — its full package may
  contain the `QCOM8075`-matching `.sys`/`.inf`. The repo currently has only the
  reference **DSDT**, not the driver binaries. **Action when device/repo online:** locate
  the FFU `Drivers/` tree, extract the Adreno `.inf`, confirm the `_HID` is `QCOM8075`.
- Second path: a caihong Windows dump (post-bring-up) to read the exact bound driver +
  IORT via `Get-PnpDeviceProperty` / ACPI table export.

## 5. Staged artifact status

- `acpi/asl/SSDT_gpu.asl` — QCOM8075 node with caihong reg/IRQ, **compiles clean** (CI),
  standalone (no `_DEP`, deps documented). NOT wired into `AcpiTables.inf`.
- To ACTIVATE after the IORT + driver are ready:
  1. Emit IORT with Apps SMMU + GPU SMMU stream ranges (per §2, confirmed against a real dump).
  2. Add CLKC/QSMU/PEP0/regulator nodes (or extend SSDT) so the `_DEP` chain resolves.
  3. Wire `SSDT_gpu.aml` into the ACPI table set; fill `PRES` GPU power GPIOs from caihong DT.
  4. Install the QCOM8075 driver; check `recon.ps1` GPU section + Device Manager code.

## 6. Recon must capture (already drafted in scripts/stage3-esp-bootstrap)
- GPU present? `Get-PnpDevice -Class Display`, hardware ID = ACPI\QCOM8075
- Status/problem code (10/43 = SMMU/IORT/dependency; 28 = no driver).
- Kernel-PnP events 411 for the GPU instance → NTSTATUS maps to which wall (§ IORT vs driver).
- Active driver name + version (tells us which FFU package to target).

## 7. Honest unknowns (resolve against a real Windows dump)
- Which GSI the QCOM8075 binds: reference 115 vs caihong kgsl 300 vs mdss 83.
- Whether MDSS window 0x200000 vs 0x840000; whether GPU core / SMMU windows belong in `_CRS`
  at all (reference puts only MDSS in MRES; SMMU lives in IORT).
- caihong GPU power/reset GPIO numbers + the gfx regulator (SPMI) mapping.
- `qcom,qsmmu-v500` standard-vs-vendor IORT representation.
