/*
 * caihong (OnePlus Pad Pro / SM8650 / pineapple) DSDT — batch-1 real content.
 *
 * Values sourced from the live Android DTB (/sys/firmware/fdt, sha256
 * b4cc451e…, docs/fdt/facts-run45.md) and cross-checked against the
 * Lenovo TB321FU factory Windows DSDT (acpi/ref/, same SM8650 SoC) and
 * the giulia WinPE-proven device set (with its IRQ numbering corrected
 * to spec GSI = SPI + 32 — factory UFS0 GSI 0x129 confirms the rule).
 *
 * Included (PE-boot minimal + console):
 *   CPU0..CPU7  ACPI0007, UID = index (pairs with MADT GICC UID/MPIDR).
 *   UFS0        QCOM24A5 0x01D84000/0x1C000 + GSI 0x129 (DT SPI 265),
 *               DEV0 _ADR 0x08 — all three values factory-confirmed.
 *   SMMU        PNP0C02 system-resource claim for apps_smmu 0x15000000
 *               (giulia recipe; HAL page-table visibility).
 *   UART        QCOM8056 (factory HID) 0x0089C000/0x4000 + GSI 0x1EE
 *               (DT SPI 462; giulia's raw-SPI 0x1CE numbering corrected).
 *
 * Deliberately excluded from v1 (gated, batch-1 follow-ups):
 *   PCI0/PCI1 + MCFG — PCIe0 is NOT powered at handoff (run#30 live:
 *   ECAM read = synchronous external abort). Windows enumerating an
 *   unpowered ECAM would fault. Re-add with the MuChain PCIe0 power-on
 *   sequence (giulia transfer list item 1).
 *   GPIO (QCOM8055), PEP0/CLKC/SPMI/PMIC hierarchy, processor containers
 *   (ACPI0010 SYSM/CLS0 + WFI0) — richer factory layout, not required to
 *   reach WinPE; added as the Windows phase progresses.
 *
 * _STA policy: 0x0B (present+enabled+functioning) for CPUs/SMMU/UART,
 * 0x0F for UFS0 (factory value).
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */
DefinitionBlock ("DSDT.aml", "DSDT", 2, "CAIHG ", "CAIHDMI ", 0x20261220)
{
    Scope (\_SB)
    {
        /* Processors — UID pairs with MADT GICC Processor UID (index);
         * MPIDR 0x0,0x100..0x700 from live DTB /cpus. */
        Device (CPU0)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, Zero)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU1)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, One)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU2)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x02)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU3)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x03)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU4)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x04)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU5)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x05)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU6)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x06)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        Device (CPU7)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x07)
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        /*
         * UFS host controller — factory-confirmed triple:
         *   _HID QCOM24A5, Memory 0x01D84000/0x0001C000, GSI 0x129
         *   (live DTB /soc/ufshc@1d84000 interrupts <0 0x109 4>,
         *    SPI 265 + 32 = 297 = 0x129; Lenovo factory uses 0x129).
         *   DEV0 _ADR 0x08 (factory; giulia's 0x10 superseded).
         */
        Device (UFS0)
        {
            Name (_HID, "QCOM24A5")
            Name (_UID, Zero)
            /* iter3.63: TB321FU factory reference dump = 0x01D84000/**0x1C000** (covers
             * ICE 0x1D88000). iter3.59 shrank to 0x3000 for the flags0-换体 PE line;
             * with PRISTINE inbox storufs (Qualcomm init path ON) the ICE window is
             * required — 0x3000 makes the driver write an out-of-range ICE VA
             * (= BSOD 0x50 write, P1=bad kernel VA, P2=1). _ADR 0x08/GSI 0x129 stay factory. */
            Name (_CCA, One)

            Method (_STA, 0, NotSerialized) { Return (0x0F) }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x01D84000, 0x0001C000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000129,
                }
            })

            Device (DEV0)
            {
                Method (_ADR, 0, NotSerialized) { Return (0x08) }
                Method (_RMV, 0, NotSerialized) { Return (Zero) }
            }
        }

        /*
         * SMMU and UART nodes were tried in DSDT.asl v2 together with UFS0 and
         * reverted here (iter3.55): PE regressed to a spinner hang. They are not
         * needed for boot; isolate UFS0 first. (SMMU PNP0C02 claim + UART QCOM8056
         * are unrelated to storufs; re-add one at a time only after boot works.)
         */

        /* iter3.64: re-add SMMU PNP0C02 claim (giulia recipe) paired with the
         * generated IORT. The iter3.55 revert rationale is void — the spinner
         * regression it blamed was the GH_WDT SMC EBS bug (fixed iter3.57).
         * PNP0C02 reserves apps_smmu MMIO so the OS does not treat it as free
         * and gives HAL/SMMU stack visibility (IORT node base 0x15000000). */
        Device (SMMU)
        {
            Name (_HID, EisaId ("PNP0C02"))
            Name (_UID, 0x0A)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                /* iter3.66: 1MB->6MB. MMU-500 CB array = GR0+0x80000,
                 * 71 CBs x 64KB -> needs ~0x4F0000; DT reg (1MB) only covers
                 * GR0 + first 8 CBs. HAL touching CB16+ through a 1MB mapping
                 * faults -> #115/#116 pre-spinner death candidate. */
                Memory32Fixed (ReadOnly, 0x15000000, 0x00600000)
            })
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }
    }
}
