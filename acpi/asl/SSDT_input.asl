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

        // TLMM top-level pin/GPIO controller. QCOM8055.
        // Real caihong DT reg = 0x0F000000 / size 0x1000000 (16MB), #gpio-cells=2,
        // #interrupt-cells=2, own aggregation GIC IRQ = 208 (level-high), phandle 0xC5.
        Device (GIO0)
        {
            Name (_HID, "QCOM8055")
            Name (_UID, Zero)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x0F000000, 0x01000000)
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

        // SPI controller (QUPv3_1 SE, spi@a90000) hosting the Novatek NT36532 touch.
        // Real caihong DT: reg 0x00A90000/0x4000, GIC IRQ = 0x165 (357) level-high.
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
                    0x00000165
                }
            })
        }

        // Novatek NT36532 touch (caihong), root-enumerated ACPI device:
        //   _HID "NVT36532" = the ID the reference tb710touch.sys binds (ACPI\NVT36532).
        //   Same shape as the same-SoC Lenovo TB321FU TSC1 (NVT36523): a top-level
        //   device that references \_SB.SPI4 through a SpiSerialBusV2 resource, NOT a
        //   child under the SPI controller (Windows binds on _HID).
        //   caihong live truth: CS0, 12 MHz (0x00B71B00), IRQ GPIO162 (edge, falling
        //   -> ActiveLow, wake), reset GPIO161, deps CLKC/SPI4/GIO0.
        Device (TSC1)
        {
            Name (_HID, "NVT36532")
            Name (_UID, Zero)
            Name (_DDN, "Novatek NT36532 touchscreen")
            Name (_DEP, Package (0x03) { CLKC, SPI4, GIO0 })
            Name (_CRS, ResourceTemplate ()
            {
                SpiSerialBusV2 (0x0000, PolarityLow, FourWireMode, 0x08,
                    ControllerInitiated, 0x00B71B00, ClockPolarityLow,
                    ClockPhaseFirst, "\\_SB.SPI4",
                    0x00, ResourceConsumer, , Exclusive,
                    )
                GpioInt (Edge, ActiveLow, ExclusiveAndWake, PullUp, 0x0000, "\\_SB.GIO0", 0x0000, ResourceConsumer)
                {
                    162
                }
                GpioIo (Exclusive, PullDefault, 0x0000, 0x0000, IoRestrictionOutputOnly, "\\_SB.GIO0", 0x00, ResourceConsumer, ,)
                {
                    161
                }
            })
        }

        // UART (QUPv3 SE14) - BT transport.
        Device (UR14)
        {
            Name (_HID, "QCOM8056")
            Name (_UID, 0x0E)
            Name (_CCA, One)
            Name (_CRS, ResourceTemplate ()
            {
                // caihong live DT qup_uart@898000: reg 0x898000/0x4000,
                // interrupts-extended = GIC SPI 0x1CD (461), wake GPIO27.
                Memory32Fixed (ReadWrite, 0x00898000, 0x00004000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x000001CD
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
