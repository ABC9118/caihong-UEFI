/**
  caihong input-chain SSDT (STAGED - not wired into the booting image).
  Minimal hand-authored Qualcomm Windows device nodes so PE/Windows can ENUMERATE the
  input peripherals. _HIDs + reg/IRQ from the same-SoC Lenovo TB321FU DSDT + caihong
  live DTB (docs/stage3-caihong-device-facts.md). Touch child = Novatek NT36532
  (caihong real GPIOs: IRQ 162, reset 161, on SPI0/CS0 @12MHz).

  Deliberately minimal (no _DEP/methods) so it compiles standalone and is safe to add.
  Enable ONE device at a time after A is validated. Real function still needs the
  matching QCOM Windows drivers (from the Lenovo/WoA FFU).
**/
DefinitionBlock ("", "SSDT", 2, "CAIHNG", "INPUT", 0x00000001)
{
    Scope (\_SB)
    {
        // Clock controller (SM8650 GCC + RPMh). Windows programs clocks via this (SCM),
        // NOT raw MMIO - this is why the UEFI XPU block does not affect Windows drivers.
        Device (CLKC)
        {
            Name (_HID, "QCOM8050")
            Name (_UID, Zero)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x00100000, 0x001F4200)   // GCC
                Memory32Fixed (ReadWrite, 0x17A20000, 0x00010000)   // RPMh
            })
        }

        // TLMM top-level pin/GPIO controller.
        Device (GIO0)
        {
            Name (_HID, "QCOM8055")
            Name (_UID, Zero)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x0F000000, 0x00300000)
            })
        }

        // QUPv3 GENI SE wrapper (serial engines parent).
        Device (QGP1)
        {
            Name (_HID, "QCOM8052")
            Name (_UID, One)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x00A00000, 0x00060000)
                Memory32Fixed (ReadWrite, 0x00AC0000, 0x00040000)
            })
        }

        // SPI controller (QUPv3 SE1) hosting the Novatek NT36532 touch.
        Device (SPI4)
        {
            Name (_HID, "QCOM8054")
            Name (_UID, 0x04)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x00A90000, 0x00004000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000185
                }
            })

            // Novatek NT36532 touch (caihong): SPI CS0, 12MHz, IRQ=GPIO162, reset=GPIO161.
            Device (TP00)
            {
                Name (_ADR, Zero)
                Name (_CCA, One)
                Name (SPID, Package (0x01) { 12000000 })
                Name (_CRS, ResourceTemplate ()
                {
                    // TODO(device-back): NT36532 IRQ = GPIO162 (GpioInterrupt / wake).
                    //   No verified GpioInterrupt syntax example exists in the working
                    //   Lenovo DSDT (touch IRQ is expressed via the SPI controller there),
                    //   so we ship only the reset GpioIo here and add the IRQ descriptor
                    //   from a real-device dump once the tablet is online.
                    GpioIo (Exclusive, PullDefault, 0x0000, 0x0000, IoRestrictionOutputOnly, "\\_SB.GIO0", 0x00, ResourceConsumer, ,)
                    {
                        161
                    }
                })
            }
        }

        // UART (QUPv3 SE14) - BT transport.
        Device (UR14)
        {
            Name (_HID, "QCOM8056")
            Name (_UID, 0x0E)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x00898000, 0x00004000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x000001ED
                }
            })
        }

        // Bluetooth (WCN kiwi). Real function needs QCOM BT driver + firmware.
        Device (BTH0)
        {
            Name (_HID, "QCOM8073")
            Name (_UID, Zero)
            Name (_CCA, One)
        }
    }
}
