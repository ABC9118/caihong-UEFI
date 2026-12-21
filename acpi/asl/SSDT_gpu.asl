/**
  caihong GPU (Adreno 750) ACPI description - STAGED, NOT wired into AcpiTables.inf.
  Goal: pre-author + CI-validate (iasl -> AML) the QCOM8075 device node so that, once
  the IORT/SMMU gate and a Windows Adreno-750 driver are ready, enabling the GPU is a
  wiring task, not a design task. Companion doc: docs/stage4-gpu-bringup-prep.md

  Sources
   - QCOM8075 structure: same-SoC Lenovo TB321FU DSDT (acpi/ref/... , GPU0 @ line 3541).
   - reg / IRQ / model: caihong live DT, archived at
       device-tree/soc/qcom,kgsl-3d0@3d00000   (GPU core, "Adreno750v2", gen7_9_1)
       device-tree/soc/kgsl-smmu@3da0000        (GPU SMMU, qcom,qsmmu-v500 + adreno-smmu)
       device-tree/soc/apps-smmu@15000000       (Apps SMMU == "QSMU" in the _DEP chain)
       device-tree/soc/qcom,mdss_mdp@ae00000    (display / SDE, qcom,sde-kms)

  HARD DEPENDENCIES (GPU0._DEP in the Lenovo reference). NONE of these are in the
  current caihong boot image, which is exactly why this file stays STAGED:
    CLKC  QCOM8050  GCC clock provider
    PEP0  <TBD>     Peripheral / power-domain provider
    QSMU  apps-smmu@15000000   Apps SMMU; IORT node + stream map REQUIRED
    GIO0  QCOM8055  TLMM (GPU power/reset GPIOs, see PRES below)
    SPMI.PVE8       regulator: GPU gfx rail enable (SPMI GPIO 0x07 on TB321FU)
  The GPU faults on the first DMA translation unless the GPU SMMU is described in the
  ACPI IORT: kgsl-smmu@3da0000, gpu_qtb@3de8000 stream range 0x0000-0x03ff, context
  banks gfx3d_user=0 / gfx3d_lpac=1 / gfx3d_secure=2
  (see acpi/candidates/iort-candidate-fields.csv rows SMMU[gpu]).

  _DEP is intentionally omitted so the file compiles standalone (unresolved object
  references in another SSDT would be warnings/errors). Add _DEP only when the
  dependent devices above exist in the same namespace as this table.
**/
DefinitionBlock ("", "SSDT", 2, "CAIHNG", "GPU0", 0x00000001)
{
    Scope (\_SB)
    {
        Device (GPU0)
        {
            Name (_HID, "QCOM8075")  // Qualcomm SM8650 GPU/display (Adreno) - Windows driver _HID
            Name (_UID, Zero)
            Name (_CLS, Package (0x03)  // PCI class code: 0x03 = display controller
            {
                0x03,
                Zero,
                Zero
            })
            Name (_CCA, One)           // Cache coherent (matches DT dma-coherent)
            Name (_ADR, Zero)

            // Current resource settings. Mirrors the Lenovo QCOM8075 MRES shape,
            // populated with caihong real values. GPU power/reset GPIOs (the reference
            // PRES: TLMM 0x85/0x48/0x49 + SPMI.PVE8 GPIO 0x07) are NOT yet captured for
            // caihong - add them here once the kgsl pinctrl/power-supply DT dump lands.
            Name (_CRS, ResourceTemplate ()
            {
                // Display / MDSS register window (caihong qcom,mdss_mdp@ae00000).
                // Lenovo MRES size = 0x200000; caihong full MDSS reg = 0x840000.
                // Use 0x200000 (driver touches the core MDSS block); widen if needed.
                Memory32Fixed (ReadWrite,
                    0x0AE00000,         // Address Base
                    0x00200000,         // Address Length
                    )
                // GPU 3D / display aggregate interrupt.
                //   Lenovo QCOM8075 _CRS IRQ = 0x073 (115).
                //   caihong real: kgsl_3d0_irq = GIC SPI 0x12C (300); mdss vsync = 0x53 (83).
                //   TODO(windows-ref): confirm which GSI the QCOM8075 driver binds;
                //   using caihong kgsl_3d0_irq (300) here pending the reference dump.
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x0000012C,
                }
            })

            // Display output enumeration (QCOM8075 is display + 3D combined).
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
                // descriptor must come from a caihong Windows display dump.
            }
        }
    }
}
