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
         * apps_smmu — system-resource claim so the Windows HAL sees the
         * IOMMU region without attaching a driver (giulia recipe,
         * live DTB /soc/apps-smmu@15000000 qcom,qsmmu-v500).
         */
        Device (SMMU)
        {
            Name (_HID, EisaId ("PNP0C02"))
            Name (_UID, 0x08)
            Name (_CCA, One)

            Name (_CRS, ResourceTemplate ()
            {
                QWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed,
                    NonCacheable, ReadWrite,
                    0x00000000,
                    0x15000000, 0x15FFFFFF, 0x00000000, 0x01000000,
                    ,, , AddressRangeMemory, TypeStatic)
            })

            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        /*
         * Debug console UART — QUP_2 SE_15 (live DTB
         * /soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000,
         * interrupts <0 0x1ce 4> => GSI 0x1EE; stdout-path 115200n8).
         * Factory HID QCOM8056 (giulia's QCOM1A16 superseded).
         */
        Device (UART)
        {
            Name (_HID, "QCOM8056")
            Name (_UID, Zero)
            Name (_CCA, Zero)
            Name (_STR, Unicode ("QUP_2_SE_15 Debug UART"))

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x0089C000, 0x00004000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x000001EE,
                }
            })

            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }
    }
}
