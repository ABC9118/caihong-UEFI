/*
 * caihong (OnePlus Pad Pro / OPD2404 / SM8650-pineapple) DSDT skeleton —
 * stage-3 batch-2 source (NOT yet embedded; content gate stage1c §3.4).
 *
 * Address evidence (all dt-live unless noted):
 *   - stock caihong.dtb (tools/dtb/caihong.dtb, same-device OEM extract)
 *   - mainline sm8650.dtsi (torvalds/linux) — SID census
 *   - Android /proc/iomem + /proc/cmdline (docs/device-adb-20261220/)
 *   - giulia archive DSDT_full_ufs_pcie.asl (same-SoC template, adopted where
 *     the hardware is SoC-level identical)
 *   - Lenovo TB321FU DSDT (SM8650 Windows factory table, giulia ref/)
 *
 * GSI convention: GSI = SPI + 32 (ACPI GICv3 standard). NOTE: giulia's
 * archived tables use survey-derived values that do NOT follow this formula
 * (their UFS IRQ 0xE9 = SPI265-32); their Windows never reached driver
 * binding so those values were never validated. We use the standard mapping.
 *
 * Build (needs iasl — see docs/stage2b-acpi-batch1.md §iacl):
 *   iasl -tc DSDT_caihong.asl
 */
DefinitionBlock ("DSDT.aml", "DSDT", 2, "CAIHG ", "CAIHONG ", 0x00008650)
{
    Scope (\_SB)
    {
        /* --------------------------------------------------------------
         * 8x CPU containers — paired 1:1 with MADT GICC UID 0..7
         * (MADT GICC entries: uid 0-7, flags 0x1 enabled, per-CPU GICRBase
         * 0x17180000 + n*0x40000, MPIDR aff1<<8|aff0 — matches giulia-final).
         * -------------------------------------------------------------- */
        Device (CPU0) { Name (_HID, "ACPI0007") Name (_UID, 0) Method (_STA) { Return (0x0B) } }
        Device (CPU1) { Name (_HID, "ACPI0007") Name (_UID, 1) Method (_STA) { Return (0x0B) } }
        Device (CPU2) { Name (_HID, "ACPI0007") Name (_UID, 2) Method (_STA) { Return (0x0B) } }
        Device (CPU3) { Name (_HID, "ACPI0007") Name (_UID, 3) Method (_STA) { Return (0x0B) } }
        Device (CPU4) { Name (_HID, "ACPI0007") Name (_UID, 4) Method (_STA) { Return (0x0B) } }
        Device (CPU5) { Name (_HID, "ACPI0007") Name (_UID, 5) Method (_STA) { Return (0x0B) } }
        Device (CPU6) { Name (_HID, "ACPI0007") Name (_UID, 6) Method (_STA) { Return (0x0B) } }
        Device (CPU7) { Name (_HID, "ACPI0007") Name (_UID, 7) Method (_STA) { Return (0x0B) } }

        /* --------------------------------------------------------------
         * UFS0 — QCOM24A5. dt: ufshc@1d84000 reg 0x01D84000/0x3000,
         * SPI 265 level-high -> GSI 297, dma-coherent, iommus SID 0x60.
         * Adjacent windows (ICE 0x01D88000/0x8000, ICE HWKM 0x01D90000/
         * 0x9000, MCQ 0x01DA0000/0x240+0x10+0x2000) kept out of _CRS —
         * the Windows QCOM UFS driver binds the HC registers only.
         * -------------------------------------------------------------- */
        Device (UFS0)
        {
            Name (_HID, "QCOM24A5")
            Name (_UID, Zero)
            Name (_CCA, One)
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    Memory32Fixed (ReadWrite, 0x01D84000, 0x00003000)
                    Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 297 }
                })
                Return (RBUF)
            }
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
            Device (DEV0) { Name (_ADR, 0x10) Method (_STA) { Return (0x0B) } Method (_RMV) { Return (Zero) } }
        }

        /* --------------------------------------------------------------
         * PCI0 — PNP0A08. dt pcie@1c00000: ECAM config 0x60100000/0x100000
         * (bus-range 0-0xff; our MCFG.aml agrees), downstream windows
         * IO 0x60200000/0x100000 and mem 0x60300000/0x3d00000 (dt ranges,
         * = /proc/iomem 60300000-63ffffff label qcom,pcie@1c00000).
         * Legacy INTx = SPI 140 -> GSI 172 (single line; MSI 141-148
         * carry the real load). WCN7850 WiFi is a native PCI function
         * (dtb node pci17cb,1107 at bus 1 dev 0) — enumerated via PCI0,
         * no DSDT node; qcwlan _DSM comes from the driver pack.
         * -------------------------------------------------------------- */
        Device (PCI0)
        {
            Name (_HID, EisaId ("PNP0A08"))
            Name (_CID, EisaId ("PNP0A03"))
            Name (_UID, Zero)
            Name (_SEG, Zero)
            Name (_BBN, Zero)
            Name (_CCA, One)
            Method (_CBA, 0, NotSerialized) { Return (0x60100000) }
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    WordBusNumber (ResourceProducer, MinFixed, MaxFixed, PosDecode,
                        0x0000, 0x0000, 0x00FF, 0x0000, 0x0100, ,, )
                    Memory32Fixed (ReadWrite, 0x60100000, 0x00100000)   // ECAM
                    DWordIO (ResourceProducer, MinFixed, MaxFixed, PosDecode, EntireRange,
                        0x00000000, 0x00000000, 0x000FFFFF, 0x60200000, 0x00100000,
                        ,, , TypeTranslation, )
                    DWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed,
                        NonCacheable, ReadWrite, 0x00000000, 0x60300000, 0x63FFFFFF,
                        0x00000000, 0x03D00000, ,, , AddressRangeMemory, TypeStatic)
                })
                Return (RBUF)
            }
            Method (_PRT, 0, NotSerialized)
            {
                Return (Package (0x04)
                {
                    Package (0x04) { 0xFFFF, Zero,  Zero, 172 },
                    Package (0x04) { 0xFFFF, One,   Zero, 172 },
                    Package (0x04) { 0xFFFF, 0x02,  Zero, 172 },
                    Package (0x04) { 0xFFFF, 0x03,  Zero, 172 }
                })
            }
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        /* PCI1 — pcie@1c08000: ECAM 0x40100000/0x100000 verified in dtb.
         * DEFERRED: no consumer on this board yet (USB-C/DP role) — stage
         * with the PCIe bring-up batch (rm9 MuChain sequence). */

        /* --------------------------------------------------------------
         * SMMU — PNP0C02 system-resource node so the Windows HAL sees the
         * IOMMU even before IORT lands (giulia pattern; their IORT work
         * continues in stage 3 with sheng IORT_Sheng.aml as donor).
         * dt: iommu@15000000 reg 0x15000000/0x100000 (GR0/GR1); the CB
         * frames extend beyond — giulia's 16MB QWordSpace adopted.
         * -------------------------------------------------------------- */
        Device (SMMU)
        {
            Name (_HID, EisaId ("PNP0C02"))
            Name (_UID, 0x08)
            Name (_CCA, One)
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    QWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed,
                        NonCacheable, ReadWrite, 0x00000000, 0x15000000, 0x15FFFFFF,
                        0x00000000, 0x01000000, ,, , AddressRangeMemory, TypeStatic)
                })
                Return (RBUF)
            }
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        /* --------------------------------------------------------------
         * GIO0 — TLMM QCOM2501. dt pinctrl@f100000 reg 0x0F100000/0x300000
         * (NOTE: the coarse 0x0F000000/0x1000000 row in our UEFI memory
         * table is a superset — the dt-live base is 0x0F100000),
         * SPI 208 -> GSI 240, gpio-controller + interrupt-controller.
         * -------------------------------------------------------------- */
        Device (GIO0)
        {
            Name (_HID, "QCOM2501")
            Name (_UID, Zero)
            Name (_CCA, Zero)
            Method (_CRS, 0, NotSerialized)
            {
                Name (RBUF, ResourceTemplate ()
                {
                    Memory32Fixed (ReadWrite, 0x0F100000, 0x00300000)
                    Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 240 }
                })
                Return (RBUF)
            }
            Method (_STA, 0, NotSerialized) { Return (0x0B) }
        }

        /* --------------------------------------------------------------
         * DEFERRED (stage-3 batches, each with its own evidence gate):
         *   MDSS/DSI (0x0AE01000/0x8F000, DSI0 0x0AE94000, DSI1 0x0AE96000)
         *     - display goes via firmware GOP (rm9 recipe: software-rendered
         *       desktop, no kernel display driver needed)
         *   WCN7850 (PCIe 0000:01:00.0, 17CB:1107) - PCI-native, qcwlan pack
         *   GPU adreno (0x3D00000, adreno_smmu 0x3DA0000 SIDs 0/1) - no
         *     public A750 KMD; deferred (rm9 runs GPU-less desktop)
         *   DWC3 USB (0x0A600000/0xFC100) - host/device role switching,
         *     stage 3/4 with rm9 pc-link + Sharky QcomUsb donor
         *   SPMI/PMIC (pineapple-mtp) + battery/thermal - stage 3 with
         *     rm9 pmic_glink or Sharky QcomPower donor
         *   touch novatek,nf_nt36532 (CSOT ppc100hb1-1 panel) - stage 3
         *     driver port (SharkyWoA NovatekTouch donor family)
         *   UART console (0x89C000) - optional; NTDBG-over-USB is the
         *     planned kernel debug route (WOA-Project lanai NTDBG.md)
         * -------------------------------------------------------------- */
    }
}
