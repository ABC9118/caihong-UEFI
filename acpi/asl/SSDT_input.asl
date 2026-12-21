/* caihong input-chain SSDT, extracted from same-SoC Lenovo TB321FU DSDT
   + NT36532 touch child (caihong real GPIOs: IRQ162/reset161). STAGED, not wired.
   Compile-validated by build-acpi (iasl). Enable one subsystem at a time. */
DefinitionBlock ("", "SSDT", 2, "CAIHNG", "INPUT", 0x00000001)
{
    Scope (\_SB)
    {
                Device (CLKC)
                {
                    Name (_HID, "QCOM8050")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DDN, "SM8650 clocks and RPMh resources")  // _DDN: DOS Device Name
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x00100000,         // Address Base
                            0x001F4200,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x17A20000,         // Address Base
                            0x00010000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x00000025,
                        }
                        Memory32Fixed (ReadOnly,
                            0x81C60000,         // Address Base
                            0x00020000,         // Address Length
                            )
                    })
                }
                Device (GIO0)
                {
                    Name (_HID, "QCOM8055")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DDN, "SM8650 top-level pin controller")  // _DDN: DOS Device Name
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Method (QGRP, 0, NotSerialized)
                    {
                        Local0 = 0xE3
                        If (I3ST)
                        {
                            Local0 |= 0x0100
                        }
        
                        If (I7ST)
                        {
                            Local0 |= 0x04
                        }
        
                        If (I8ST)
                        {
                            Local0 |= 0x08
                        }
        
                        If (IAST)
                        {
                            Local0 |= 0x10
                        }
        
                        If (TDMP)
                        {
                            Local0 |= 0x0200
                        }
        
                        Return (Local0)
                    }
        
                    Name (RSVD, Package (0x05)
                    {
                        0x28, 
                        0x29, 
                        0x2A, 
                        0x2B, 
                        0x4A
                    })
                    Method (QRES, 2, NotSerialized)
                    {
                        Local0 = Package (0x02){}
                        ToInteger (Arg0, Local0 [Zero])
                        ToBuffer (Arg1, Local0 [One])
                        Return (Local0)
                    }
        
                    Method (GPIN, 1, Serialized)
                    {
                        Switch (ToInteger (Arg0))
                        {
                            Case (Zero)
                            {
                                Return (QRES (^^SPI4.DRIV, ^^SPI4._CRS))
                            }
                            Case (One)
                            {
                                Return (QRES (^^I2C6.DRIV, ^^I2C6._CRS))
                            }
                            Case (0x02)
                            {
                                Return (QRES (^^I2C7.DRIV, ^^I2C7._CRS))
                            }
                            Case (0x03)
                            {
                                Return (QRES (^^I2C8.DRIV, ^^I2C8._CRS))
                            }
                            Case (0x04)
                            {
                                Return (QRES (^^IC10.DRIV, ^^IC10._CRS))
                            }
                            Case (0x05)
                            {
                                Return (QRES (^^UR14.DRIV, ^^UR14._CRS))
                            }
                            Case (0x06)
                            {
                                Return (QRES (^^UR15.DRIV, ^^UR15._CRS))
                            }
                            Case (0x07)
                            {
                                Return (^^TSC1._CRS) /* \_SB_.TSC1._CRS */
                            }
                            Case (0x08)
                            {
                                Return (QRES (^^I2C3.DRIV, ^^I2C3._CRS))
                            }
                            Case (0x09)
                            {
                                Return (RSVD) /* \_SB_.GIO0.RSVD */
                            }
                            Case (0x0A)
                            {
                                Return (^^PCI0.PRST) /* \_SB_.PCI0.PRST */
                            }
                            Case (0x0B)
                            {
                                Return (QRES (0x08, ^^ADSP.ADCM.AUCD.TPRS))
                            }
        
                        }
        
                        Return (Ones)
                    }
        
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared, ,, )
                        {
                            0x000000F0,
                        }
                        Memory32Fixed (ReadWrite,
                            0x0F100000,         // Address Base
                            0x00300000,         // Address Length
                            )
                    })
                }
                Device (QGP1)
                {
                    Name (_HID, "QCOM8052")  // _HID: Hardware ID
                    Name (_UID, One)  // _UID: Unique ID
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        CLKC
                    })
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x00A00000,         // Address Base
                            0x00060000,         // Address Length
                            )
                        Memory32Fixed (ReadOnly,
                            0x00AC0000,         // Address Base
                            0x00002000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x00000139,
                        }
                    })
                }
                Device (QGP2)
                {
                    Name (_HID, "QCOM8052")  // _HID: Hardware ID
                    Name (_UID, 0x02)  // _UID: Unique ID
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Method (_STA, 0, NotSerialized)  // _STA: Status
                    {
                        Return (Q2ST) /* \_SB_.Q2ST */
                    }
        
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        CLKC
                    })
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x00800000,         // Address Base
                            0x00060000,         // Address Length
                            )
                        Memory32Fixed (ReadOnly,
                            0x008C0000,         // Address Base
                            0x00002000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x0000026E,
                        }
                    })
                }
                Device (PDC0)
                {
                    Name (_HID, "QCOM806C")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DDN, "SM8650 power domain interrupt routing")  // _DDN: DOS Device Name
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x0B220000,         // Address Base
                            0x00030000,         // Address Length
                            )
                    })
                }
                Device (UR14)
                {
                    Name (_HID, "QCOM8056")  // _HID: Hardware ID
                    Name (_UID, 0x0E)  // _UID: Unique ID
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Name (_DEP, Package (0x02)  // _DEP: Dependencies
                    {
                        CLKC, 
                        GIO0
                    })
                    Name (DRIV, 0x02)
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x00898000,         // Address Base
                            0x00004000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x000001ED,
                        }
                        PinFunction (Exclusive, PullNone, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x0018,
                                0x001B
                            }
                        PinFunction (Exclusive, PullDown, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x0019
                            }
                        PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x001A
                            }
                    })
                }
                Device (UR15)
                {
                    Name (_HID, "QCOM8056")  // _HID: Hardware ID
                    Name (_UID, 0x0F)  // _UID: Unique ID
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Name (_DEP, Package (0x02)  // _DEP: Dependencies
                    {
                        CLKC, 
                        GIO0
                    })
                    Name (DRIV, 0x02)
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x0089C000,         // Address Base
                            0x00004000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x000001EE,
                        }
                        PinFunction (Exclusive, PullNone, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x001E,
                                0x001F
                            }
                    })
                }
                Device (SPI4)
                {
                    Name (_HID, "QCOM8054")  // _HID: Hardware ID
                    Name (_UID, 0x04)  // _UID: Unique ID
                    Name (_CCA, One)  // _CCA: Cache Coherency Attribute
                    Name (_DEP, Package (0x03)  // _DEP: Dependencies
                    {
                        CLKC, 
                        GIO0, 
                        QGP1
                    })
                    Name (DRIV, 0x06)
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x00A90000,         // Address Base
                            0x00004000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x00000185,
                        }
                        PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x0033
                            }
                        PinFunction (Exclusive, PullDown, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x0030,
                                0x0031,
                                0x0032
                            }
                    })
                
                    Device (TP00)
                    {
                        Name (_ADR, Zero)  // SPI chip select 0
                        Name (_HID, "NTC0001")  // Novatek NT36532 (placeholder _HID; confirm vs driver)
                        Name (_CID, "NTC0001")
                        Name (_CCA, One)
                        Name (CSBP, 0x00)
                        Name (SPCK, 0x00)
                        Name (TWML, 0x0A)
                        Name (SPID, Package (0x01) { 12000000 })  // 12 MHz
                        Name (_CRS, ResourceTemplate ()
                        {
                            GpioInterrupt (PullUp, ActiveHigh, ExclusiveAndWake, 0, "\_SB.GIO0")
                            { 162 }   // touch IRQ GPIO
                            GpioIo (Exclusive, PullDefault, 0, 0, IoRestrictionOutputOnly, "\_SB.GIO0")
                            { 161 }   // reset GPIO
                        })
                    }
        }
                Device (BTH0)
                {
                    Name (_HID, "QCOM8073")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_STA, 0x0F)  // _STA: Status
                    Name (_DEP, Package (0x04)  // _DEP: Dependencies
                    {
                        CLKC, 
                        PDC0, 
                        GIO0, 
                        UR14
                    })
                    Name (_S0W, 0x02)  // _S0W: S0 Device Wake State
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        UartSerialBusV2 (0x0001C200, DataBitsEight, StopBitsOne,
                            0xC0, LittleEndian, ParityTypeNone, FlowControlHardware,
                            0x0020, 0x0020, "\\_SB.UR14",
                            0x00, ResourceConsumer, , Exclusive,
                            )
                        Interrupt (ResourceConsumer, Edge, ActiveHigh, ExclusiveAndWake, ,, )
                        {
                            0x0000023D,
                        }
                        GpioIo (Exclusive, PullNone, 0x0000, 0x0640, IoRestrictionOutputOnly,
                            "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                            )
                            {   // Pin list
                                0x0011
                            }
                    })
                }
                Device (SPMI)
                {
                    Name (_HID, "QCOM8058")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DDN, "SM8650 SPMI PMIC arbiter")  // _DDN: DOS Device Name
                    Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                    {
                        Memory32Fixed (ReadWrite,
                            0x0C400000,         // Address Base
                            0x00003000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x0C500000,         // Address Base
                            0x00400000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x0C440000,         // Address Base
                            0x00080000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x0C4C0000,         // Address Base
                            0x00020000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x0C42D000,         // Address Base
                            0x00004000,         // Address Length
                            )
                    })
                }
    }
}
