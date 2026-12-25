/**
  caihong GPU (Adreno 750) ACPI description - WIRED since iter3.51 (AcpiTables.inf
  [Binaries] + uefi/scripts/build.sh iasl compile; deployed FD carries SSDT-GPU0 208B).
  Goal: pre-author + CI-validate (iasl -> AML) the device node so that, once the driver
  is deployed + tested, enabling the GPU is a wiring task, not a design task.
  Companion doc: docs/stage4-gpu-bringup-prep.md

  KEY SOURCE OF TRUTH (obtained 2026-12-21): a working community WDDM port for the
  SAME SoC - "tb710gpu / Adreno750" (Xiaomi Pad 6S Pro SM8550 -> SM8650 port, freedreno
  based). Its .inf binds  ACPI\QCOM0750  (and a vendor fallback ACPI\TB710GPU). The
  .sys is a WDDM 2.7 display+3D miniport: dxgkrnl delivers the interrupt; the driver
  MapIo()s the GPU core / SMMU / GMU / GPUCC / GCC by FIXED physical address and programs
  the KGSL SMMU context banks ITSELF -> NO ACPI IORT is required for this driver.
  (ddi.c: "IoMmuSupported = 0; SM8550/8650 ACPI does not expose Windows HAL IOMMU for
   KGSL SMMU CB0"; hw.c hard-codes PA_KGSL_SMMU 0x3DA0000, INTIDs GPU=332/MDSS=115.)

  caihong real values (device-tree/soc, archived) all MATCH the driver's map:
    qcom,kgsl-3d0@3d00000  -> PA_KGSL 0x3D00000/0x40000, kgsl_3d0_irq = GIC SPI 300
    kgsl-smmu@3da0000       -> PA_KGSL_SMMU 0x3DA0000/0x40000  (driver self-manages)
    gpu_qtb@3de8000         -> stream range 0x0000-0x03ff      (driver self-manages)
    qcom,mdss_mdp@ae00000   -> MDSS 0xAE00000, mdss irq = GIC SPI 83 (INTID 115)

  What Windows/dxgkrnl actually needs from this node (so kept in _CRS):
    - the display (MDSS) MMIO window + the GPU/display interrupts  -> attached by dxgkrnl
    - the _HID the driver matches (QCOM0750) + _CLS display class
  Everything else (SMMU/GMU/GPUCC/GCC/RSCC/QTB) the driver MapIo()s directly by PA, so it
  is intentionally NOT placed in _CRS (avoid Windows resource rebalancing guessing).
  _DEP (CLKC/PEP0/QSMU/regulator in the Lenovo ref) is omitted: this freedreno driver
  drives clocks/power itself via GPUCC/GCC + SMC, so it does not wait on those ACPI nodes.
**/
DefinitionBlock ("", "SSDT", 2, "CAIHNG", "GPU0", 0x00000001)
{
    Scope (\_SB)
    {
        Device (GPU0)
        {
            Name (_HID, "QCOM0750")   // <- the _HID the Adreno 750 WDDM driver binds (per Adreno750.inf)
            Name (_CID, Package (0x01) { "TB710GPU" }) // vendor fallback the same .inf accepts (caihong may use QCOM0750 only)
            Name (_UID, Zero)
            Name (_CLS, Package (0x03)  // PCI class code: 0x03 = display controller
            {
                0x03,
                Zero,
                Zero
            })
            Name (_CCA, One)           // Cache coherent (matches DT dma-coherent)
            Name (_ADR, Zero)

            Name (_CRS, ResourceTemplate ()
            {
                // Display / MDSS register window (caihong qcom,mdss_mdp@ae00000).
                // dxgkrnl uses this + the display interrupt for the WDDM source path.
                Memory32Fixed (ReadWrite, 0x0AE00000, 0x00200000)
                // KGSL 3D core window (caihong qcom,kgsl-3d0@3d00000).
                Memory32Fixed (ReadWrite, 0x03D00000, 0x00040000)
                // GPU 3D interrupt: DT GIC SPI 300 -> ACPI GIC INTID 332 (0x14C)
                // = the Adreno750 driver's hard-coded INTID 332.
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x0000014C
                }
                // MDSS vsync interrupt: DT GIC SPI 83 -> ACPI GIC INTID 115 (0x73)
                // = the driver's INTID 115 and Lenovo GPU0 DSDT's 0x73.
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000073
                }
            })

            // Display output enumeration (QCOM8075/0750 is display + 3D combined).
            Name (RINF, Package (0x01) { "MDSS" })
            Name (_DOD, Package (0x01)  // _DOD: Display Output Devices
            {
                0x0110
            })
            Device (MON0)
            {
                Name (_ADR, 0x0110)
                // Panel _ROM/_DSM omitted: the TB321FU _ROM blob is a 1600x2560 CSOT
                // panel and does NOT match caihong (CSOT nt36532, 2120x3000). Real panel
                // descriptor must come from a caihong Windows display dump / the port's
                // disp.c timings (NOT copied blindly).
            }
        }
    }
}
