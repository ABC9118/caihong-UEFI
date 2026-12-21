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
        // Real caihong DT: reg 0x00A90000/0x4000, GIC SPI 0x165 (357) level-high.
        // ACPI Interrupt() carries the GIC INTID = DT SPI + 32 = 0x185 (389)
        // (same convention as Lenovo DSDT: e.g. its GPU MDSS IRQ 0x73 = DT 83 + 32).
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
        }

        // Novatek NT36532 touch (caihong): root-enumerated ACPI device, _HID "NVT36532"
        // = the ID the reference tb710touch.sys binds (ACPI\NVT36532).
        // Shape follows the same-SoC Sheng SSDT TPL0 (NVTK3653): a self-mapping driver
        // (tb710touch maps GENI SE4 + TLMM GPIO161/162 directly by physical address, and
        // bypasses the Windows SPI class driver) needs only the SE4 window + GIC IRQ in
        // _CRS - no SpiSerialBusV2 / GpioInt source references that would require a
        // QCOM SPI / GPIO driver to be present for the device to start.
        //   GIC IRQ = DT SPI 0x165 + 32 = 0x185 (389), level-high.
        //   DT truth: CS0, 12 MHz, IRQ GPIO162 (edge/falling, wake), reset GPIO161.
        Device (TSC1)
        {
            Name (_HID, "NVT36532")
            Name (_UID, Zero)
            Name (_DDN, "Novatek NT36532 touchscreen")
            Name (_S0W, 0x04)
            Method (_STA, 0, NotSerialized)
            {
                Return (0x0F)
            }

            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x00A90000, 0x00004000)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Shared, ,, )
                {
                    0x00000185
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
                // interrupts-extended = GIC SPI 0x1CD (461) -> ACPI INTID 0x1ED (493).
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
