/*
 * caihong minimal DSDT compile candidate.
 *
 * This is NOT a bootable DSDT.  It only adds conservative, compile-only
 * CPU and PCIe0 device candidates on top of the ASL smoke skeleton.
 *
 * CPU _UID values match the current MADT GICC candidate UID 0..7, but the
 * final CPU topology and enabled state still require UEFI MADT/MPIDR and
 * Windows boot validation.
 *
 * PCI0 _CRS memory windows are decoded from the DT PCIe0 ranges and are
 * candidates only.  ECAM remains owned by MCFG; final PCI resource assignment
 * must be checked against UEFI/Windows PCI enumeration.
 *
 * UFS, USB, MDSS/GOP, SPMI/PMIC, thermal and battery devices are intentionally
 * not added yet because their ACPI HID/resource/control methods are not gated.
 */
DefinitionBlock ("DSDT.aml", "DSDT", 2, "CAIHG", "CAIHDSDT", 0x20261218)
{
    Scope (\_SB)
    {
        Device (CPU0)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, Zero)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU1)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, One)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU2)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x02)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU3)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x03)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU4)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x04)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU5)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x05)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU6)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x06)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (CPU7)
        {
            Name (_HID, "ACPI0007")
            Name (_UID, 0x07)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }
        }

        Device (PCI0)
        {
            Name (_HID, "PNP0A08")
            Name (_CID, "PNP0A03")
            Name (_UID, Zero)

            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }

            Name (_CRS, ResourceTemplate ()
            {
                WordBusNumber (ResourceProducer, MinFixed, MaxFixed, PosDecode,
                    0x0000, 0x0000, 0x00FF, 0x0000, 0x0100)

                QWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed,
                    Cacheable, ReadWrite,
                    0x0000000000000000,
                    0x60200000, 0x602FFFFF, 0x00000000, 0x00100000)

                QWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed,
                    Cacheable, ReadWrite,
                    0x0000000000000000,
                    0x60300000, 0x63FFFFFF, 0x00000000, 0x03D00000)
            })
        }
    }
}
