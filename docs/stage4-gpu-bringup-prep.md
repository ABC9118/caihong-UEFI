# Stage 4 — GPU (Adreno 750) bring-up prep

Offline preparation for the QCOM Adreno-750 GPU bring-up. Nothing here is enabled
in the boot image; it pre-authoring + CI-validating so activation later is wiring, not
design. Staged ACPI node: `acpi/asl/SSDT_gpu.asl` (compiled by `build-acpi`).

## 0. BREAKTHROUGH (2026-12-21) — same-SoC Adreno 750 WDDM driver WITH SOURCE exists

From `厂商/联想小新/woa初版驱动.zip` (工作区仓外; tb710 = same SM8650 SoC as caihong), folder `tb710gpu/`:
- **`Adreno750.inf` binds `ACPI\QCOM0750`** (+ vendor `ACPI\TB710GPU`). => caihong GPU
  device `_HID` must be **QCOM0750** (the earlier QCOM8075 guess was the SM8550-era ID).
- **`Adreno750.sys` is a WDDM 2.7 display+3D miniport** (`DxgkDdiAddDevice/StartDevice/
  InterruptRoutine/ControlInterrupt*`). Class=Display. dxgkrnl delivers the interrupt.
- **freedreno / Mesa based** (UMD `adreno740_d3d12umd.dll`, `vulkan_freedreno.dll`,
  `adreno740_ogl.dll`) + KMD source `src/*.c` (`hw.c`,`ddi.c`,`eng.c`,`a740_sched.c`,
  `smc_arm64.S`). Provenance: Xiaomi Pad 6S Pro (SM8550/Adreno740) being adapted to
  SM8650 (offsets labelled "SM8650 ... was 0x.. on SM8550").
- **NO ACPI IORT NEEDED.** The driver MapIo()s GPU core/SMMU/GMU/GPUCC/GCC by fixed PA and
  programs the KGSL SMMU context banks itself (`hw.c` CB0/CB2 page tables, ASIDs, TLBI).
  `ddi.c`: `IoMmuSupported = 0; /* ACPI does not expose Windows HAL IOMMU for KGSL CB0 */`.
  => the earlier "IORT is THE GPU wall" is **void for this driver**.
- **Firmware + install path known**: loads
  `C:\Windows\System32\drivers\adreno750\{gmu_gen70900.bin, gen70900_zap.mbn, gen70900_sqe.fw}`
  (all in `tb710gpu/pkg/firmware/`).
- **Driver PA/INTID map == caihong DT** (verified): KGSL 0x3D00000, KGSL-SMMU 0x3DA0000,
  GPU-QTB 0x3DE8000, MDSS 0xAE00000; GPU irq SPI 300 (INTID 332), MDSS irq SPI 83 (INTID 115).

Implication: GPU shifts from "may be impossible" to "deploy this .sys (re-signed for
caihong test mode) + the staged QCOM0750 node + firmware, then validate the GMU/power
sequence on caihong". NOT blind-copy: targets tb710/xiaomi; caihong panel, GPU power GPIOs
and any mid-port SM8650 offsets still need on-device confirmation.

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

## 4. Driver source situation — SOLVED (was the biggest open risk)

- **Adreno 750 Windows driver now in hand** with source + firmware + UMD (tb710gpu, same
  SM8650 SoC). Binds `ACPI\QCOM0750`. freedreno/Mesa based. See §0.
- §2's IORT wall is **not required by this driver** (it self-manages the KGSL SMMU). IORT
  would still matter for any OTHER (e.g. stock Qualcomm) GPU driver, kept here for reference.
- Remaining risk is NOT "no driver" but: (a) test-signing/rebuilding for caihong, (b) the
  GMU/power sequence being mid-port (SM8550->SM8650 offsets), (c) caihong-specific panel +
  GPU power GPIOs. All resolve by on-device validation once Windows runs.

## 5. Staged artifact status

- `acpi/asl/SSDT_gpu.asl` — **QCOM0750** node with caihong MDSS+KGSL windows + GPU(300)/
  MDSS(83) interrupts, **compiles clean** (CI), standalone. NOT wired into `AcpiTables.inf`.
- To ACTIVATE:
  1. Wire `SSDT_gpu.aml` into the ACPI table set (`_HID` QCOM0750).
  2. Deploy `Adreno750.sys` + UMD dlls + firmware to `C:\Windows\System32\drivers\adreno750\`.
  3. Re-sign / enable test signing for caihong.
  4. Check `recon.ps1` GPU section + Device Manager (bind to ACPI\QCOM0750, problem code).

## 6. Recon must capture (already drafted in scripts/stage3-esp-bootstrap)
- GPU present? `Get-PnpDevice -Class Display`, hardware ID = `ACPI\QCOM0750`.
- Status/problem code (10 = init/power; 43 = driver-reported fault; 28 = no driver bound).
- Kernel-PnP events 411 for the GPU instance → NTSTATUS (GMU boot vs SMMU vs clock).
- Active driver name + version (confirms Adreno750.sys bound).

## 7. Honest unknowns (resolve against a real Windows dump / on-device)
- Whether the driver reads `_CRS` for the display window/IRQ, or attaches purely on the
  hardcoded INTID 332/115. (WDDM path suggests dxgkrnl uses _CRS interrupt for vsync; the
  .sys also hardcodes INTIDs — verify on device.)
- caihong GPU power/reset GPIO numbers + gfx regulator (SPMI) mapping (tb710 PRES not valid
  for caihong — do NOT copy 0x85/0x48/0x49/SPMI 0x07 blindly).
- Whether the driver's SM8550->SM8650 offsets are complete for caihong (check GMU boot log).
- Whether any region needs an IORT/SRAT reservation to stop Windows reassigning the GPU MMIO
  that the driver MapIo()s by fixed PA.
