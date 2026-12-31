/*
 * OPD2404 (OnePlus Pad Pro, SM8650 / pineapple) WCN7850 Wi-Fi SSDT
 * Installed at runtime from UEFI loader (PcieWifiLoader.efi) via
 * EFI_ACPI_TABLE_PROTOCOL.InstallAcpiTable before bootmgfw starts.
 *
 * Modelled on TB710FU DSDT dbg103-wifi (same PCIe0 topology and IRQ routing):
 *  - ECAM MCFG base = 0x60000000 (Bus 0..1), Bus 1 Dev 0 EP config = 0x60100000
 *  - OPD2404 DT pcie0 ranges: IO 0x60200000/0x100000, MEM 0x60300000/0x3d00000
 *  - _PRT INTA..INTD = GIC INTID 181..184 (DT SPI 0x95..0x98 + 32)
 *  - WIRQ (ACPI\TBI0001) owns GICv3-MBI SPIs 800..815 for tb710wcn.sys bridge
 */
DefinitionBlock ("", "SSDT", 2, "YCCCX ", "WCN7850 ", 0x20261231)
{
    Scope (\_SB)
    {
        Device (RES0)
        {
            Name (_HID, EisaId ("PNP0C02"))
            Name (_UID, Zero)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite,
                    0x60000000,         // PCIe0 ECAM / DBI window (Bus 0..1)
                    0x00200000,
                    )
            })
        }

        Device (PCI0)
        {
            Name (_HID, EisaId ("PNP0A08"))
            Name (_CID, EisaId ("PNP0A03"))
            Name (_SEG, Zero)
            Name (_BBN, Zero)
            Name (_UID, Zero)
            Name (_CCA, One)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }

            Name (_CRS, ResourceTemplate ()
            {
                WordBusNumber (ResourceProducer, MinFixed, MaxFixed, PosDecode,
                    0x0000,             // Granularity
                    0x0000,             // Range Minimum (bus 0)
                    0x0001,             // Range Maximum (bus 1)
                    0x0000,             // Translation Offset
                    0x0002,             // Length (Bus 0..1)
                    ,, )
                DWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed, NonCacheable, ReadWrite,
                    0x00000000,         // Granularity
                    0x60200000,         // Range Minimum
                    0x63FFFFFF,         // Range Maximum
                    0x00000000,         // Translation Offset
                    0x03E00000,         // Length (62 MB covering OPD2404 IO 1M + MEM 61M)
                    ,, , AddressRangeMemory, TypeStatic)
            })

            Name (_PRT, Package ()
            {
                Package () { 0x0000FFFF, 0x00, Zero, 181 },
                Package () { 0x0000FFFF, 0x01, Zero, 182 },
                Package () { 0x0000FFFF, 0x02, Zero, 183 },
                Package () { 0x0000FFFF, 0x03, Zero, 184 }
            })

            Device (RP00)
            {
                Name (_ADR, Zero)
                Name (_PRT, Package ()
                {
                    Package () { 0x0000FFFF, 0x00, Zero, 181 },
                    Package () { 0x0000FFFF, 0x01, Zero, 182 },
                    Package () { 0x0000FFFF, 0x02, Zero, 183 },
                    Package () { 0x0000FFFF, 0x03, Zero, 184 }
                })
            }

            Method (_OSC, 4, NotSerialized)
            {
                CreateDWordField (Arg3, 0x00, CDW1)
                If (Arg0 == ToUUID ("33db4d5b-1ff7-401c-9657-7441c03dd766"))
                {
                    CreateDWordField (Arg3, 0x04, CDW2)
                    CreateDWordField (Arg3, 0x08, CDW3)
                    Local0 = CDW3 & 0x1D
                    If (Arg1 != One)
                    {
                        CDW1 |= 0x08
                    }
                    If (CDW3 != Local0)
                    {
                        CDW1 |= 0x10
                    }
                    CDW3 = Local0
                    Return (Arg3)
                }
                Else
                {
                    CDW1 |= 0x04
                    Return (Arg3)
                }
            }

            Method (_DSM, 4, NotSerialized)
            {
                If (Arg0 == ToUUID ("e5c937d0-3553-4d7a-9117-ea4d19c3434d"))
                {
                    If (Arg2 == Zero)
                    {
                        Return (Buffer () { 0x21 })
                    }
                    If (Arg2 == 0x05)
                    {
                        Return (One)
                    }
                }
                Return (Buffer () { 0x00 })
            }
        }

        Device (WIRQ)
        {
            Name (_HID, "TBI0001")
            Name (_UID, Zero)
            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive, ,, )
                {
                    800, 801, 802, 803, 804, 805, 806, 807,
                    808, 809, 810, 811, 812, 813, 814, 815
                }
            })
        }
    }
}
