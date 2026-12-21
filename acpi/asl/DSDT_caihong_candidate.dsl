/*
 * Intel ACPI Component Architecture
 * AML/ASL+ Disassembler version 20251212 (64-bit version)
 * Copyright (c) 2000 - 2025 Intel Corporation
 * 
 * Disassembling to symbolic ASL+ operators
 *
 * Disassembly of acpi/ref/Lenovo-TB321FU-DSDT.aml
 *
 * Original Table Header:
 *     Signature        "DSDT"
 *     Length           0x00004D22 (19746)
 *     Revision         0x02
 *     Checksum         0x98
 *     OEM ID           "LENOVO"
 *     OEM Table ID     "TB321FU"
 *     OEM Revision     0x00000005 (5)
 *     Compiler ID      "INTL"
 *     Compiler Version 0x20240927 (539232551)
 */
DefinitionBlock ("", "DSDT", 2, "LENOVO", "TB321FU", 0x00000005)
{
    External (_SB_.ADSP.ADCM.AUCD.TPRS, BuffObj)

    Scope (_SB)
    {
        Name (PSUB, "MTP08650")
        Name (SOID, 0xFFFFFFFF)
        Name (STOR, 0xABCABCAB)
        Name (SIDS, "899800000000000")
        Name (SIDV, 0xFFFFFFFF)
        Name (SVMJ, 0xFFFF)
        Name (SVMI, 0xFFFF)
        Name (SDFE, 0xFFFF)
        Name (SFES, "899800000000000")
        Name (SIDM, 0x0000000FFFFFFFFF)
        Name (SUFS, 0xFFFFFFFF)
        Name (PUS3, 0xFFFFFFFF)
        Name (SUS3, 0xFFFFFFFF)
        Name (SIDT, 0xFFFFFFFF)
        Name (SOSN, 0xAAAAAAAABBBBBBBB)
        Name (PLST, 0xFFFFFFFF)
        Name (EMUL, 0xFFFFFFFF)
        Name (SJTG, 0xFFFFFFFF)
        Name (RMTB, 0xAAAAAAAA)
        Name (RMTX, 0xBBBBBBBB)
        Name (RFMB, 0xCCCCCCCC)
        Name (RFMS, 0xDDDDDDDD)
        Name (RFAB, 0xEEEEEEEE)
        Name (RFAS, 0x77777777)
        Name (TCMA, 0xDEADBEEF)
        Name (TCML, 0xBEEFDEAD)
        Name (SOSI, 0xDEADBEEFFFFFFFFF)
        Name (PRP0, 0xFFFFFFFF)
        Name (PRP1, 0xFFFFFFFF)
        Name (PRP2, 0xFFFFFFFF)
        Name (PRP3, 0xFFFFFFFF)
        Name (PRP4, 0xFFFFFFFF)
        Name (PRP5, 0xFFFFFFFF)
        Name (PRP6, 0xFFFFFFFF)
        Name (DPP0, Zero)
        Name (CCST, Zero)
        Name (HSFL, Zero)
        Name (QUFN, Zero)
        Device (UFS0)
        {
            Name (_HID, "QCOM24A5")  // _HID: Hardware ID
            Alias (PSUB, _SUB)
            Alias (^EMUL, EMUL)
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (0x0F)
            }

            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x01D84000,         // Address Base
                    0x0001C000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000129,
                }
            })
            Device (DEV0)
            {
                Method (_ADR, 0, NotSerialized)  // _ADR: Address
                {
                    Return (0x08)
                }

                Method (_RMV, 0, NotSerialized)  // _RMV: Removal Status
                {
                    Return (Zero)
                }
            }
        }

        Device (SYSM)
        {
            Name (_HID, "ACPI0010" /* Processor Container Device */)  // _HID: Hardware ID
            Name (_UID, 0x00200000)  // _UID: Unique ID
            Device (CLS0)
            {
                Name (_HID, "ACPI0010" /* Processor Container Device */)  // _HID: Hardware ID
                Name (_UID, 0x10)  // _UID: Unique ID
                Name (WFI0, Package (0x0A)
                {
                    One, 
                    One, 
                    One, 
                    Zero, 
                    Zero, 
                    Zero, 
                    ResourceTemplate ()
                    {
                        Register (FFixedHW, 
                            0x20,               // Bit Width
                            0x00,               // Bit Offset
                            0x00000000FFFFFFFF, // Address
                            0x03,               // Access Size
                            )
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    "WFI"
                })
                Name (SILV, Package (0x0A)
                {
                    0x1A2C, 
                    0x0514, 
                    One, 
                    One, 
                    Zero, 
                    Zero, 
                    ResourceTemplate ()
                    {
                        Register (FFixedHW, 
                            0x20,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000040000004, // Address
                            0x03,               // Access Size
                            )
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    "Silver core collapse"
                })
                Name (GOLD, Package (0x0A)
                {
                    0x1FC8, 
                    0x076C, 
                    One, 
                    One, 
                    Zero, 
                    Zero, 
                    ResourceTemplate ()
                    {
                        Register (FFixedHW, 
                            0x20,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000040000004, // Address
                            0x03,               // Access Size
                            )
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    "Gold core collapse"
                })
                Name (PRIM, Package (0x0A)
                {
                    0x1D38, 
                    0x073A, 
                    One, 
                    One, 
                    Zero, 
                    Zero, 
                    ResourceTemplate ()
                    {
                        Register (FFixedHW, 
                            0x20,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000040000004, // Address
                            0x03,               // Access Size
                            )
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    ResourceTemplate ()
                    {
                        Register (SystemMemory, 
                            0x00,               // Bit Width
                            0x00,               // Bit Offset
                            0x0000000000000000, // Address
                            ,)
                    }, 

                    "Prime core collapse"
                })
                Name (SLPI, Package (0x05)
                {
                    Zero, 
                    Zero, 
                    0x02, 
                    WFI0, 
                    SILV
                })
                Name (GLPI, Package (0x05)
                {
                    Zero, 
                    Zero, 
                    0x02, 
                    WFI0, 
                    GOLD
                })
                Name (PLPI, Package (0x05)
                {
                    Zero, 
                    Zero, 
                    0x02, 
                    WFI0, 
                    PRIM
                })
                Device (CPU0)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (SLPI) /* \_SB_.SYSM.CLS0.SLPI */
                    }
                }

                Device (CPU1)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, One)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (SLPI) /* \_SB_.SYSM.CLS0.SLPI */
                    }
                }

                Device (CPU2)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x02)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (GLPI) /* \_SB_.SYSM.CLS0.GLPI */
                    }
                }

                Device (CPU3)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x03)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (GLPI) /* \_SB_.SYSM.CLS0.GLPI */
                    }
                }

                Device (CPU4)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x04)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (GLPI) /* \_SB_.SYSM.CLS0.GLPI */
                    }
                }

                Device (CPU5)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x05)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (GLPI) /* \_SB_.SYSM.CLS0.GLPI */
                    }
                }

                Device (CPU6)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x06)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (GLPI) /* \_SB_.SYSM.CLS0.GLPI */
                    }
                }

                Device (CPU7)
                {
                    Name (_HID, "ACPI0007" /* Processor Device */)  // _HID: Hardware ID
                    Name (_UID, 0x07)  // _UID: Unique ID
                    Method (_LPI, 0, NotSerialized)  // _LPI: Low Power Idle States
                    {
                        Return (PLPI) /* \_SB_.SYSM.CLS0.PLPI */
                    }
                }
            }
        }

        Device (PEP0)
        {
            Name (_HID, "QCOM8051")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                CLKC
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x17D91000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x17D92000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x17D93000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x17D94000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x17D90000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x0000003E,
                }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x0000003F,
                }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000033,
                }
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000302,
                }
            })
        }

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

        Scope (CLKC)
        {
            Name (WRSC, Package (0x0B)
            {
                Package (0x04)
                {
                    "PPP_RESOURCE_ID_SMPS4_I", 
                    0x03AC, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_SMPS2_C", 
                    0x03D0, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_SMPS3_C", 
                    0x03D0, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_SMPS1_C", 
                    0x0524, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_SMPS6_C", 
                    0x0748, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO15_B", 
                    0x0708, 
                    0x07, 
                    "vrm.qf"
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO3_C", 
                    0x04B0, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO1_I", 
                    0x0370, 
                    0x07, 
                    ""
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO3_I", 
                    0x04B0, 
                    0x07, 
                    "vrm.qlnk"
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_CLK1_A", 
                    Zero, 
                    Zero, 
                    "rfclka1"
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_BOB1_B", 
                    0x0CE0, 
                    0x07, 
                    ""
                }
            })
            Name (WLPS, Package (0x0A)
            {
                "PPP_RESOURCE_ID_SMPS4_I", 
                "PPP_RESOURCE_ID_SMPS2_C", 
                "PPP_RESOURCE_ID_SMPS3_C", 
                "PPP_RESOURCE_ID_SMPS1_C", 
                "PPP_RESOURCE_ID_SMPS6_C", 
                "PPP_RESOURCE_ID_LDO15_B", 
                "PPP_RESOURCE_ID_LDO3_C", 
                "PPP_RESOURCE_ID_LDO1_I", 
                "PPP_RESOURCE_ID_LDO3_I", 
                "PPP_RESOURCE_ID_CLK1_A"
            })
            Name (BTPS, Package (0x08)
            {
                "PPP_RESOURCE_ID_SMPS4_I", 
                "PPP_RESOURCE_ID_SMPS2_C", 
                "PPP_RESOURCE_ID_SMPS3_C", 
                "PPP_RESOURCE_ID_SMPS1_C", 
                "PPP_RESOURCE_ID_SMPS6_C", 
                "PPP_RESOURCE_ID_LDO15_B", 
                "PPP_RESOURCE_ID_LDO3_C", 
                "PPP_RESOURCE_ID_CLK1_A"
            })
            Name (WCPS, Package (0x03)
            {
                "PPP_RESOURCE_ID_SMPS6_C", 
                "PPP_RESOURCE_ID_LDO15_B", 
                "PPP_RESOURCE_ID_BOB1_B"
            })
            Name (WSPS, Package (0x04)
            {
                "PPP_RESOURCE_ID_SMPS1_C", 
                "PPP_RESOURCE_ID_SMPS6_C", 
                "PPP_RESOURCE_ID_LDO15_B", 
                "PPP_RESOURCE_ID_LDO3_C"
            })
            Name (RPWR, Package (0x03)
            {
                WRSC, 
                WLPS, 
                BTPS
            })
            Name (DPPS, Package (0x04)
            {
                "PPP_RESOURCE_ID_SMPS3_C", 
                "PPP_RESOURCE_ID_SMPS1_C", 
                "PPP_RESOURCE_ID_LDO1_I", 
                "PPP_RESOURCE_ID_LDO3_I"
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

        Device (QSMU)
        {
            Name (_HID, "QCOM80F2")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x15000000,         // Address Base
                    0x00100000,         // Address Length
                    )
            })
            Name (SMAP, Package (0x02)
            {
                0x02, 
                Package (0x11)
                {
                    Package (0x03)
                    {
                        0x02, 
                        Zero, 
                        Package (0x02)
                        {
                            Package (0x04)
                            {
                                Zero, 
                                Zero, 
                                0x1400, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0100, 
                                Zero, 
                                0x1401, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        0x02, 
                        One, 
                        Package (0x06)
                        {
                            Package (0x04)
                            {
                                0x87030100, 
                                One, 
                                0x1C80, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x87030102, 
                                0x03, 
                                0x1C84, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x87030106, 
                                0x07, 
                                0x1C88, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x87030110, 
                                0x0F, 
                                0x1C90, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x87030120, 
                                0x1F, 
                                0x1CA0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x87030150, 
                                0x3F, 
                                0x1CC0, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.GPU0", 
                        Package (0x20)
                        {
                            Package (0x04)
                            {
                                0x01030000, 
                                Zero, 
                                0x1C00, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030001, 
                                Zero, 
                                0x1C02, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x00030000, 
                                Zero, 
                                0x0900, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x00030001, 
                                Zero, 
                                0x0902, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x00030002, 
                                Zero, 
                                0x0D00, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x00030003, 
                                Zero, 
                                0x0D02, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x000A0000, 
                                Zero, 
                                0x0901, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x000A0001, 
                                Zero, 
                                0x0D01, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x06030000, 
                                Zero, 
                                0x29DC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x06030001, 
                                Zero, 
                                0x2DDC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x06030002, 
                                Zero, 
                                0x29FC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x06030003, 
                                Zero, 
                                0x2DFC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x060A0000, 
                                Zero, 
                                0x29DD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x060A0001, 
                                Zero, 
                                0x2DDD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x060A0002, 
                                Zero, 
                                0x29FD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x060A0003, 
                                Zero, 
                                0x2DFD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C030000, 
                                One, 
                                0x04E6, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C030002, 
                                Zero, 
                                0x04F2, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C030003, 
                                One, 
                                0x04F6, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C030005, 
                                One, 
                                0x04F8, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C030007, 
                                Zero, 
                                0x04FF, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C090000, 
                                Zero, 
                                0x04F3, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C090001, 
                                One, 
                                0x04FC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0C090003, 
                                Zero, 
                                0x04FE, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x04030000, 
                                Zero, 
                                0x2180, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x04030001, 
                                Zero, 
                                0x21A0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x04030002, 
                                Zero, 
                                0x2187, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x04090000, 
                                Zero, 
                                0x2181, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x04090001, 
                                Zero, 
                                0x2185, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x040A0000, 
                                Zero, 
                                0x2183, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x040B0000, 
                                Zero, 
                                0x2184, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x040B0001, 
                                Zero, 
                                0x21A4, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.JPGE", 
                        Package (0x02)
                        {
                            Package (0x04)
                            {
                                0x02030000, 
                                Zero, 
                                0x20C0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x02030001, 
                                Zero, 
                                0x20E0, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.ARPC", 
                        Package (0x39)
                        {
                            Package (0x04)
                            {
                                0x17030034, 
                                Zero, 
                                0x1803, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030035, 
                                Zero, 
                                0x1804, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030036, 
                                Zero, 
                                0x1805, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030037, 
                                Zero, 
                                0x1806, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030038, 
                                Zero, 
                                0x1807, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030000, 
                                Zero, 
                                0x1181, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030001, 
                                Zero, 
                                0x11A1, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030002, 
                                Zero, 
                                0x1581, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030003, 
                                Zero, 
                                0x15A1, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030004, 
                                Zero, 
                                0x1182, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030005, 
                                Zero, 
                                0x11A2, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030006, 
                                Zero, 
                                0x1582, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030007, 
                                Zero, 
                                0x15A2, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030008, 
                                Zero, 
                                0x1183, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030009, 
                                Zero, 
                                0x11A3, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000A, 
                                Zero, 
                                0x1583, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000B, 
                                Zero, 
                                0x15A3, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000C, 
                                Zero, 
                                0x1184, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000D, 
                                Zero, 
                                0x11A4, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000E, 
                                Zero, 
                                0x1584, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703000F, 
                                Zero, 
                                0x15A4, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030010, 
                                Zero, 
                                0x1185, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030011, 
                                Zero, 
                                0x11A5, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030012, 
                                Zero, 
                                0x1585, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030013, 
                                Zero, 
                                0x15A5, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030014, 
                                Zero, 
                                0x1186, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030015, 
                                Zero, 
                                0x11A6, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030016, 
                                Zero, 
                                0x1586, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030017, 
                                Zero, 
                                0x15A6, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030018, 
                                Zero, 
                                0x1187, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030019, 
                                Zero, 
                                0x11A7, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001A, 
                                Zero, 
                                0x1587, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001B, 
                                Zero, 
                                0x15A7, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001C, 
                                Zero, 
                                0x1188, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001D, 
                                Zero, 
                                0x11A8, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001E, 
                                Zero, 
                                0x1588, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703001F, 
                                Zero, 
                                0x15A8, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030020, 
                                Zero, 
                                0x118B, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030021, 
                                Zero, 
                                0x11AB, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030022, 
                                Zero, 
                                0x158B, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030023, 
                                Zero, 
                                0x15AB, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030024, 
                                Zero, 
                                0x118C, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030025, 
                                Zero, 
                                0x11AC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030026, 
                                Zero, 
                                0x158C, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030027, 
                                Zero, 
                                0x15AC, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030028, 
                                Zero, 
                                0x118D, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030029, 
                                Zero, 
                                0x11AD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002A, 
                                Zero, 
                                0x158D, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002B, 
                                Zero, 
                                0x15AD, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002C, 
                                Zero, 
                                0x118E, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002D, 
                                Zero, 
                                0x11AE, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002E, 
                                Zero, 
                                0x158E, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x1703002F, 
                                Zero, 
                                0x15AE, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030030, 
                                Zero, 
                                0x118F, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030031, 
                                Zero, 
                                0x11AF, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030032, 
                                Zero, 
                                0x158F, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x17030033, 
                                Zero, 
                                0x15AF, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.IPA", 
                        Package (0x05)
                        {
                            Package (0x04)
                            {
                                0x0B030000, 
                                Zero, 
                                0x0480, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0B030001, 
                                Zero, 
                                0x0481, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0B030002, 
                                Zero, 
                                0x0482, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0B030003, 
                                Zero, 
                                0x0483, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0B030004, 
                                Zero, 
                                0x0484, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.USBA", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x07030002, 
                                Zero, 
                                0x180F, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.QDSS", 
                        Package (0x02)
                        {
                            Package (0x04)
                            {
                                0x19030000, 
                                Zero, 
                                0x04A0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x19030001, 
                                Zero, 
                                0x04C0, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.ADSP.ADCM", 
                        Package (0x04)
                        {
                            Package (0x04)
                            {
                                0x07030000, 
                                Zero, 
                                0x1801, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x07030020, 
                                Zero, 
                                0x1061, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x07030021, 
                                Zero, 
                                0x1001, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x07030022, 
                                Zero, 
                                0x1081, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.SDC1", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x88030000, 
                                Zero, 
                                0x0C00, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.SDC2", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x86030000, 
                                Zero, 
                                0x0540, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.UFS0", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x81030000, 
                                Zero, 
                                0x60, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.URS0", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x80030000, 
                                Zero, 
                                0xE0, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.URS1", 
                        Package (0x01)
                        {
                            Package (0x04)
                            {
                                0x80030001, 
                                Zero, 
                                0xA0, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.GPU0.AVS0", 
                        Package (0x19)
                        {
                            Package (0x04)
                            {
                                0x01030000, 
                                Zero, 
                                0x2000, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030001, 
                                Zero, 
                                0x2020, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030002, 
                                Zero, 
                                0x2040, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030003, 
                                Zero, 
                                0x2062, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030004, 
                                Zero, 
                                0x0800, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030005, 
                                Zero, 
                                0x0820, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030006, 
                                Zero, 
                                0x0840, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030007, 
                                Zero, 
                                0x0860, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030008, 
                                Zero, 
                                0x0880, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030009, 
                                Zero, 
                                0x08A0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000A, 
                                Zero, 
                                0x08C0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000B, 
                                Zero, 
                                0x08E0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000C, 
                                Zero, 
                                0x0C00, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000D, 
                                Zero, 
                                0x0C20, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000E, 
                                Zero, 
                                0x0C40, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x0103000F, 
                                Zero, 
                                0x0C60, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030010, 
                                Zero, 
                                0x0C80, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030011, 
                                Zero, 
                                0x0CA0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030012, 
                                Zero, 
                                0x0CC0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030013, 
                                Zero, 
                                0x0CE0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030014, 
                                Zero, 
                                0x2080, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030015, 
                                Zero, 
                                0x20A0, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030016, 
                                Zero, 
                                0x2140, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030017, 
                                Zero, 
                                0x2100, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x01030018, 
                                Zero, 
                                0x2120, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.QGP1", 
                        Package (0x03)
                        {
                            Package (0x04)
                            {
                                0x03000001, 
                                Zero, 
                                0xB6, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x03000002, 
                                Zero, 
                                0xB8, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x03000004, 
                                Zero, 
                                0xA3, 
                                Zero
                            }
                        }
                    }, 

                    Package (0x03)
                    {
                        One, 
                        "\\_SB.QGP2", 
                        Package (0x03)
                        {
                            Package (0x04)
                            {
                                0x03000001, 
                                Zero, 
                                0x0436, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x03000002, 
                                Zero, 
                                0x0438, 
                                Zero
                            }, 

                            Package (0x04)
                            {
                                0x03000004, 
                                Zero, 
                                0x0423, 
                                Zero
                            }
                        }
                    }
                }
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

        Device (I2C3)
        {
            Name (_HID, "QCOM8053")  // _HID: Hardware ID
            Name (_UID, 0x03)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (I3ST) /* \_SB_.I3ST */
            }

            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                CLKC, 
                GIO0
            })
            Name (DRIV, 0x02)
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x00A8C000,         // Address Base
                    0x00004000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000184,
                }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x002C,
                        0x002D
                    }
            })
        }

        Device (I2C6)
        {
            Name (_HID, "QCOM8053")  // _HID: Hardware ID
            Name (_UID, 0x06)  // _UID: Unique ID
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
                    0x00A98000,         // Address Base
                    0x00004000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x0000018B,
                }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x0038,
                        0x0039
                    }
            })
        }

        Device (I2C7)
        {
            Name (_HID, "QCOM8053")  // _HID: Hardware ID
            Name (_UID, 0x07)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (I7ST) /* \_SB_.I7ST */
            }

            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                CLKC, 
                GIO0
            })
            Name (DRIV, 0x02)
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x00A9C000,         // Address Base
                    0x00004000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000263,
                }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x003C,
                        0x003D
                    }
            })
        }

        Device (I2C8)
        {
            Name (_HID, "QCOM8053")  // _HID: Hardware ID
            Name (_UID, 0x08)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (I8ST) /* \_SB_.I8ST */
            }

            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                CLKC, 
                GIO0
            })
            Name (DRIV, 0x02)
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x00880000,         // Address Base
                    0x00004000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000195,
                }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x0000,
                        0x0001
                    }
            })
        }

        Device (IC10)
        {
            Name (_HID, "QCOM8053")  // _HID: Hardware ID
            Name (_UID, 0x0A)  // _UID: Unique ID
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (IAST) /* \_SB_.IAST */
            }

            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                CLKC, 
                GIO0
            })
            Name (DRIV, 0x02)
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x00888000,         // Address Base
                    0x00004000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000268,
                }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x0008,
                        0x0009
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

        Device (PM01)
        {
            Name (_HID, "QCOM8069")  // _HID: Hardware ID
            Name (_UID, 0x0100)  // _UID: Unique ID
            Method (PDRQ, 0, NotSerialized)
            {
                Return (One)
            }

            Name (_DDN, "SM8650 PMIC interrupt controller")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x03)  // _DEP: Dependencies
            {
                SPMI, 
                PDC0, 
                ^SPMI.PMB1.GPIO
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000201,
                }
                GpioIo (Exclusive, PullUp, 0x0000, 0x0000, IoRestrictionInputOnly,
                    "\\_SB.SPMI.PMB1.GPIO", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0005
                    }
            })
        }

        Scope (SPMI)
        {
            Device (PMK0)
            {
                Name (_HID, "QCOM8060")  // _HID: Hardware ID
                Name (_UID, Zero)  // _UID: Unique ID
                Name (_DDN, "PMK8550")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }

                Device (SDM2)
                {
                    Name (_HID, "QCOM805A")  // _HID: Hardware ID
                    Name (_UID, Zero)  // _UID: Unique ID
                    Name (_DDN, "PMK8550 SDAM2")  // _DDN: DOS Device Name
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (PMB1)
            {
                Name (_HID, "QCOM8061")  // _HID: Hardware ID
                Name (_UID, One)  // _UID: Unique ID
                Name (_DDN, "PM8550")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, One)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (VSC2)
            {
                Name (_HID, "QCOM8062")  // _HID: Hardware ID
                Name (_UID, 0x02)  // _UID: Unique ID
                Name (_DDN, "PM8550VS-C")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x02)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (VSD3)
            {
                Name (_HID, "QCOM8062")  // _HID: Hardware ID
                Name (_UID, 0x03)  // _UID: Unique ID
                Name (_DDN, "PM8550VS-D")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x03)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (VSE4)
            {
                Name (_HID, "QCOM8062")  // _HID: Hardware ID
                Name (_UID, 0x04)  // _UID: Unique ID
                Name (_DDN, "PM8550VS-E")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x04)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (VSG6)
            {
                Name (_HID, "QCOM8062")  // _HID: Hardware ID
                Name (_UID, 0x06)  // _UID: Unique ID
                Name (_DDN, "PM8550VS-G")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x06)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (PMB7)
            {
                Name (_HID, "QCOM8063")  // _HID: Hardware ID
                Name (_UID, 0x07)  // _UID: Unique ID
                Name (_DDN, "PM8550B")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x07)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }

            Device (PVE8)
            {
                Name (_HID, "QCOM8064")  // _HID: Hardware ID
                Name (_UID, 0x08)  // _UID: Unique ID
                Name (_DDN, "PM8550VE")  // _DDN: DOS Device Name
                Device (GPIO)
                {
                    Name (_HID, "QCOM8065")  // _HID: Hardware ID
                    Name (_UID, 0x08)  // _UID: Unique ID
                    Name (_DEP, Package (0x01)  // _DEP: Dependencies
                    {
                        SPMI
                    })
                }
            }
        }

        Device (BTNS)
        {
            Name (_HID, "ACPI0011" /* Generic Buttons Device */)  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                PM01
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                GpioInt (Edge, ActiveBoth, Exclusive, PullDown, 0x0000,
                    "\\_SB.PM01", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x003E
                    }
                GpioInt (Edge, ActiveBoth, Exclusive, PullUp, 0x05DC,
                    "\\_SB.PM01", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x000B
                    }
                GpioInt (Edge, ActiveBoth, Exclusive, PullDown, 0x0000,
                    "\\_SB.PM01", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x003F
                    }
            })
            Name (_DSD, Package (0x02)  // _DSD: Device-Specific Data
            {
                ToUUID ("fa6bd625-9ce8-470d-a2c7-b3ca36c4282e") /* Generic Buttons Device */, 
                Package (0x04)
                {
                    Package (0x05)
                    {
                        Zero, 
                        One, 
                        Zero, 
                        One, 
                        0x0D
                    }, 

                    Package (0x05)
                    {
                        One, 
                        Zero, 
                        One, 
                        One, 
                        0x81
                    }, 

                    Package (0x05)
                    {
                        One, 
                        One, 
                        One, 
                        0x0C, 
                        0xE9
                    }, 

                    Package (0x05)
                    {
                        One, 
                        0x02, 
                        One, 
                        0x0C, 
                        0xEA
                    }
                }
            })
        }

        Device (IPCC)
        {
            Name (_HID, "QCOM8066")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DDN, "SM8650 APPS inter-processor communication controller")  // _DDN: DOS Device Name
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x00406000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000105,
                }
            })
        }

        Device (AOSS)
        {
            Name (_HID, "QCOM8068")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DDN, "SM8650 AOSS QMP mailbox")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                IPCC
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x0C300000,         // Address Base
                    0x00000400,         // Address Length
                    )
            })
        }

        Device (RSTS)
        {
            Name (_HID, "QCOM806B")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DDN, "SM8650 RPMh sleep statistics")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                AOSS
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadOnly,
                    0x0C3F0000,         // Address Base
                    0x00000400,         // Address Length
                    )
            })
        }

        Device (GLNK)
        {
            Name (_HID, "QCOM8067")  // _HID: Hardware ID
            Name (_UID, 0x02)  // _UID: Unique ID
            Name (_DDN, "SM8650 ADSP GLINK")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                IPCC
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x81D00000,         // Address Base
                    0x00200000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x01F43000,         // Address Base
                    0x00000004,         // Address Length
                    )
            })
        }

        Device (SMP2)
        {
            Name (_HID, "QCOM806A")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DDN, "SM8650 ADSP and CDSP SMP2P")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                GLNK, 
                IPCC
            })
        }

        Device (PCI0)
        {
            Name (_HID, EisaId ("PNP0A08") /* PCI Express Bus */)  // _HID: Hardware ID
            Name (_CID, EisaId ("PNP0A03") /* PCI Bus */)  // _CID: Compatible ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (PRST, Package (0x01)
            {
                0x5E
            })
            Name (_SEG, Zero)  // _SEG: PCI Segment
            Name (_BBN, Zero)  // _BBN: BIOS Bus Number
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (MCOK, 0, Serialized)
            {
                DataTableRegion (MCFG, "MCFG", "", "")
                Field (MCFG, ByteAcc, NoLock, Preserve)
                {
                    Offset (0x04), 
                    MLEN,   32, 
                    Offset (0x2C), 
                    ME00,   128, 
                    ME01,   128, 
                    ME02,   128, 
                    ME03,   128, 
                    ME04,   128, 
                    ME05,   128, 
                    ME06,   128
                }

                Local0 = MLEN /* \_SB_.PCI0.MCOK.MLEN */
                If ((((Local0 < 0x3C) || (Local0 > 0x9C)) || ((
                    (Local0 - 0x2C) % 0x10) != Zero)))
                {
                    Return (Zero)
                }

                Local1 = ((Local0 - 0x2C) / 0x10)
                Local2 = Zero
                Local3 = Zero
                Local4 = Zero
                Local5 = Buffer (0x10){}
                CreateField (Local5, Zero, 0x80, ENTR)
                CreateQWordField (Local5, Zero, BASE)
                CreateWordField (Local5, 0x08, SEGM)
                CreateByteField (Local5, 0x0A, BMIN)
                CreateByteField (Local5, 0x0B, BMAX)
                While ((Local2 < Local1))
                {
                    Switch (ToInteger (Local2))
                    {
                        Case (Zero)
                        {
                            ENTR = ME00 /* \_SB_.PCI0.MCOK.ME00 */
                        }
                        Case (One)
                        {
                            ENTR = ME01 /* \_SB_.PCI0.MCOK.ME01 */
                        }
                        Case (0x02)
                        {
                            ENTR = ME02 /* \_SB_.PCI0.MCOK.ME02 */
                        }
                        Case (0x03)
                        {
                            ENTR = ME03 /* \_SB_.PCI0.MCOK.ME03 */
                        }
                        Case (0x04)
                        {
                            ENTR = ME04 /* \_SB_.PCI0.MCOK.ME04 */
                        }
                        Case (0x05)
                        {
                            ENTR = ME05 /* \_SB_.PCI0.MCOK.ME05 */
                        }
                        Case (0x06)
                        {
                            ENTR = ME06 /* \_SB_.PCI0.MCOK.ME06 */
                        }
                        Default
                        {
                            Return (Zero)
                        }

                    }

                    If ((BMIN > BMAX))
                    {
                        Return (Zero)
                    }

                    If ((SEGM == Zero))
                    {
                        If ((P0QP && ((BMIN != Zero) || (BMAX != One))))
                        {
                            Return (Zero)
                        }

                        If ((BMIN == Zero))
                        {
                            If ((BASE != 0x60000000))
                            {
                                Return (Zero)
                            }

                            Local3++
                        }

                        If (((BMIN <= One) && (BMAX >= One)))
                        {
                            If ((BASE != 0x60000000))
                            {
                                Return (Zero)
                            }

                            Local4++
                        }
                    }

                    Local2++
                }

                Return (((Local3 == One) && (Local4 == One)))
            }

            Method (_DEP, 0, NotSerialized)  // _DEP: Dependencies
            {
                If (P0QP)
                {
                    Return (Package (0x01)
                    {
                        QPPX
                    })
                }

                Return (Package (0x00){})
            }

            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                If (P0QP)
                {
                    If (^^QPPX.RDY0)
                    {
                        Return (0x0F)
                    }

                    Return (Zero)
                }

                If ((PRP0 == One))
                {
                    If (MCOK ())
                    {
                        Return (0x0F)
                    }
                }

                Return (Zero)
            }

            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                WordBusNumber (ResourceProducer, MinFixed, MaxFixed, PosDecode,
                    0x0000,             // Granularity
                    0x0000,             // Range Minimum
                    0x0001,             // Range Maximum
                    0x0000,             // Translation Offset
                    0x0002,             // Length
                    ,, )
                DWordMemory (ResourceProducer, PosDecode, MinFixed, MaxFixed, NonCacheable, ReadWrite,
                    0x00000000,         // Granularity
                    0x60300000,         // Range Minimum
                    0x63FFFFFF,         // Range Maximum
                    0x00000000,         // Translation Offset
                    0x03D00000,         // Length
                    ,, , AddressRangeMemory, TypeStatic)
            })
            Name (_PRT, Package (0x04)  // _PRT: PCI Routing Table
            {
                Package (0x04)
                {
                    0xFFFF, 
                    Zero, 
                    Zero, 
                    0xB5
                }, 

                Package (0x04)
                {
                    0xFFFF, 
                    One, 
                    Zero, 
                    0xB6
                }, 

                Package (0x04)
                {
                    0xFFFF, 
                    0x02, 
                    Zero, 
                    0xB7
                }, 

                Package (0x04)
                {
                    0xFFFF, 
                    0x03, 
                    Zero, 
                    0xB8
                }
            })
            Method (_OSC, 4, Serialized)  // _OSC: Operating System Capabilities
            {
                If ((SizeOf (Arg3) < 0x04))
                {
                    Return (Buffer (0x04)
                    {
                         0x02                                             // .
                    })
                }

                CreateDWordField (Arg3, Zero, OSCF)
                If ((Arg0 != ToUUID ("33db4d5b-1ff7-401c-9657-7441c03dd766") /* PCI Host Bridge Device */))
                {
                    OSCF |= 0x04
                    Return (Arg3)
                }

                If ((Arg1 != One))
                {
                    OSCF |= 0x08
                    Return (Arg3)
                }

                If (((Arg2 != 0x03) || (SizeOf (Arg3) != 0x0C)))
                {
                    OSCF |= 0x02
                    Return (Arg3)
                }

                CreateDWordField (Arg3, 0x08, CTRL)
                Local0 = (CTRL & 0x10)
                If ((Local0 != CTRL))
                {
                    OSCF |= 0x10
                    CTRL = Local0
                }

                Return (Arg3)
            }

            Device (RP00)
            {
                Name (_ADR, Zero)  // _ADR: Address
            }
        }

        Device (QPPX)
        {
            Name (_HID, "QCOM806D")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Name (RDY0, Zero)
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (P0QP) /* \_SB_.P0QP */
            }

            Name (_DEP, Package (0x03)  // _DEP: Dependencies
            {
                CLKC, 
                GIO0, 
                AOSS
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x01C00000,         // Address Base
                    0x00003000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x01C06000,         // Address Base
                    0x00002000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x60000000,         // Address Base
                    0x00000F1D,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x60000F20,         // Address Base
                    0x000000A8,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x60001000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x60100000,         // Address Base
                    0x00000010,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x01FF1100,         // Address Base
                    0x00000004,         // Address Length
                    )
                GpioIo (Exclusive, PullDown, 0x0000, 0x0000, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x005E
                    }
                GpioIo (Exclusive, PullUp, 0x0000, 0x0640, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0010
                    }
                PinFunction (Exclusive, PullUp, 0x0001, "\\_SB.GIO0", 0x00,
                    ResourceConsumer, ,)
                    {   // Pin list
                        0x005F
                    }
            })
            OperationRegion (GCVO, SystemMemory, 0x00152000, 0x0C)
            Field (GCVO, DWordAcc, NoLock, Preserve)
            {
                VOT0,   32, 
                Offset (0x08), 
                VOT8,   32
            }

            OperationRegion (GCPW, SystemMemory, 0x0016B008, 0x1000)
            Field (GCPW, DWordAcc, NoLock, Preserve)
            {
                PWR0,   32, 
                Offset (0xFFC), 
                PHY0,   32
            }

            Method (QCHK, 0, Serialized)
            {
                Local0 = Zero
                If (^^PCI0.MCOK ())
                {
                    Local0 |= One
                }

                Local1 = PWR0 /* \_SB_.QPPX.PWR0 */
                Local2 = PHY0 /* \_SB_.QPPX.PHY0 */
                If ((((Local1 != 0xFFFFFFFF) && (Local2 != 0xFFFFFFFF)) && (
                    (Local1 & Local2) & 0x00010000)))
                {
                    Local0 |= 0x02
                }

                Local1 = VOT8 /* \_SB_.QPPX.VOT8 */
                Local2 = VOT0 /* \_SB_.QPPX.VOT0 */
                If (((((Local1 != 0xFFFFFFFF) && (Local2 != 0xFFFFFFFF)) && 
                    ((Local1 & 0x7F) == 0x7F)) && ((Local2 & 0x00081000) == 0x00081000)))
                {
                    Local0 |= 0x04
                }

                Return (Local0)
            }

            Method (PONL, 0, Serialized)
            {
                If (!RDY0)
                {
                    RDY0 = One
                    Notify (_SB, Zero) // Bus Check
                }

                Return (One)
            }

            Method (POFF, 0, Serialized)
            {
                If (RDY0)
                {
                    RDY0 = Zero
                    Notify (_SB, Zero) // Bus Check
                }

                Return (Zero)
            }
        }

        Device (PILC)
        {
            Name (_HID, "QCOM806E")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                TREE
            })
            Method (PRNG, 1, Serialized)
            {
                Switch (ToInteger (Arg0))
                {
                    Case (Zero)
                    {
                        Return (Mid (_CRS, (0x20 >> 0x03), 0x08))
                    }
                    Case (One)
                    {
                        Return (Mid (_CRS, (0x80 >> 0x03), 0x08))
                    }
                    Case (0x02)
                    {
                        Return (Mid (_CRS, (0xE0 >> 0x03), 0x08))
                    }
                    Case (0x03)
                    {
                        Return (Mid (_CRS, (0x0140 >> 0x03), 0x08))
                    }
                    Case (0x04)
                    {
                        Return (Mid (_CRS, (0x01A0 >> 0x03), 0x08))
                    }
                    Case (0x05)
                    {
                        Return (Mid (_CRS, (0x0200 >> 0x03), 0x08))
                    }
                    Case (0x06)
                    {
                        Return (Mid (_CRS, (0x0260 >> 0x03), 0x08))
                    }
                    Case (0x07)
                    {
                        Return (Mid (_CRS, (0x02C0 >> 0x03), 0x08))
                    }
                    Case (0x08)
                    {
                        Return (Mid (_CRS, (0x0320 >> 0x03), 0x08))
                    }

                }

                Return (Buffer (Zero){})
            }
        }

        Device (ADSP)
        {
            Name (_HID, "QCOM8070")  // _HID: Hardware ID
            Name (_UID, One)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x04)  // _DEP: Dependencies
            {
                PILC, 
                SMP2, 
                AOSS, 
                CLKC
            })
            Method (BIMG, 0, NotSerialized)
            {
                Return (DSPB) /* \_SB_.DSPB */
            }

            Device (SLM1)
            {
                Name (_ADR, Zero)  // _ADR: Address
                Name (_CCA, Zero)  // _CCA: Cache Coherency Attribute
                Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                {
                    Memory32Fixed (ReadWrite,
                        0x06C40000,         // Address Base
                        0x0002C000,         // Address Length
                        )
                    Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                    {
                        0x000000C3,
                    }
                })
                Method (_STA, 0, NotSerialized)  // _STA: Status
                {
                    Return (0x0F)
                }
            }

            Device (ADCM)
            {
                Name (_ADR, One)  // _ADR: Address
                Name (_DEP, Package (0x02)  // _DEP: Dependencies
                {
                    GLNK, 
                    QSMU
                })
                Method (_STA, 0, NotSerialized)  // _STA: Status
                {
                    Return (0x0F)
                }

                Method (ACAL, 0, NotSerialized)
                {
                    Return (ACPF) /* \_SB_.ACPF */
                }

                Method (TCFG, 0, NotSerialized)
                {
                    Return (Package (0x13)
                    {
                        One, 
                        0xBB80, 
                        0x08, 
                        0x20, 
                        Zero, 
                        One, 
                        One, 
                        One, 
                        0x08, 
                        0x20, 
                        0xFF, 
                        Zero, 
                        Zero, 
                        Zero, 
                        0x02, 
                        One, 
                        0x0202, 
                        One, 
                        Zero
                    })
                }

                Device (AUCD)
                {
                    Name (_ADR, Zero)  // _ADR: Address
                    Name (_DEP, Package (0x04)  // _DEP: Dependencies
                    {
                        CLKC, 
                        GIO0, 
                        ^^^I2C8.AWL0, 
                        ^^^I2C8.AWR0
                    })
                    Name (TPRS, ResourceTemplate ()
                    {
                        PinFunction (Exclusive, PullNone, 0x0001, "\\_SB.GIO0", 0x00,
                            ResourceConsumer, ,)
                            {   // Pin list
                                0x0079,
                                0x007A,
                                0x007B,
                                0x007C
                            }
                    })
                    Name (LPRS, ResourceTemplate ()
                    {
                        Memory32Fixed (ReadWrite,
                            0x06D44000,         // Address Base
                            0x00001000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06AC0000,         // Address Base
                            0x00001000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06AE0000,         // Address Base
                            0x00001000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06E80000,         // Address Base
                            0x00020000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06AD0000,         // Address Base
                            0x00010000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06D30000,         // Address Base
                            0x00010000,         // Address Length
                            )
                        GpioIo (Exclusive, PullNone, 0x0000, 0x0640, IoRestrictionOutputOnly,
                            "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                            )
                            {   // Pin list
                                0x006B
                            }
                    })
                    Name (WSAR, ResourceTemplate ()
                    {
                        Memory32Fixed (ReadWrite,
                            0x06B00000,         // Address Base
                            0x00001000,         // Address Length
                            )
                        Memory32Fixed (ReadWrite,
                            0x06B10000,         // Address Base
                            0x00010000,         // Address Length
                            )
                        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                        {
                            0x000000CA,
                        }
                        GpioIo (Exclusive, PullNone, 0x0000, 0x0640, IoRestrictionOutputOnly,
                            "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                            )
                            {   // Pin list
                                0x004D
                            }
                    })
                    Method (WCFG, 0, NotSerialized)
                    {
                        Local0 = Package (0x0C)
                            {
                                0x0708, 
                                Zero, 
                                0x0708, 
                                0x0708, 
                                0x4B, 
                                0x96, 
                                0xED, 
                                0x01F4, 
                                0x01F4, 
                                0x01F4, 
                                0x01F4, 
                                0x01F4
                            }
                        Local0 [One] = MBV2 /* \_SB_.ADSP.ADCM.AUCD.MBV2 */
                        Return (Local0)
                    }

                    Method (_CRS, 0, NotSerialized)  // _CRS: Current Resource Settings
                    {
                        If (WSAP)
                        {
                            Return (ConcatenateResTemplate (LPRS, WSAR))
                        }

                        Return (LPRS) /* \_SB_.ADSP.ADCM.AUCD.LPRS */
                    }

                    Method (_STA, 0, NotSerialized)  // _STA: Status
                    {
                        Return (0x0F)
                    }
                }
            }
        }

        Device (NSP0)
        {
            Name (_HID, "QCOM8071")  // _HID: Hardware ID
            Name (_UID, 0x12)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x04)  // _DEP: Dependencies
            {
                PILC, 
                SMP2, 
                AOSS, 
                CLKC
            })
            Method (BIMG, 0, NotSerialized)
            {
                Return (DSPB) /* \_SB_.DSPB */
            }
        }

        Device (SPSS)
        {
            Name (_HID, "QCOM8072")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x01)  // _DEP: Dependencies
            {
                PILC
            })
        }

        Scope (PILC)
        {
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x9DF00000,         // Address Base
                    0x04080000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9DE80000,         // Address Base
                    0x00080000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9CA00000,         // Address Base
                    0x01400000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9DE00000,         // Address Base
                    0x00080000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9B0A0000,         // Address Base
                    0x001E0000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9B09A000,         // Address Base
                    0x00002000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9B300000,         // Address Base
                    0x00800000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9BB00000,         // Address Base
                    0x00800000,         // Address Length
                    )
                Memory32Fixed (ReadWrite,
                    0x9C300000,         // Address Base
                    0x00700000,         // Address Length
                    )
            })
        }

        Device (PMBM)
        {
            Name (_HID, "QCOM8074")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_DEP, Package (0x02)  // _DEP: Dependencies
            {
                GLNK, 
                ADSP
            })
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                If (DSPB)
                {
                    Return (0x0F)
                }

                Return (Zero)
            }
        }

        Device (TREE)
        {
            Name (_HID, "QCOM806F")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Alias (PSUB, _SUB)
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadWrite,
                    0x82600000,         // Address Base
                    0x00100000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive, ,, )
                {
                    0x000003C2,
                }
            })
        }

        Device (GPU0)
        {
            Name (_HID, "QCOM8075")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_CLS, Package (0x03)  // _CLS: Class Code
            {
                0x03, 
                Zero, 
                Zero
            })
            Name (_CCA, One)  // _CCA: Cache Coherency Attribute
            Method (_STA, 0, NotSerialized)  // _STA: Status
            {
                Return (DSTA) /* \_SB_.DSTA */
            }

            Name (MRES, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite,
                    0x0AE00000,         // Address Base
                    0x00200000,         // Address Length
                    )
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, )
                {
                    0x00000073,
                }
            })
            Method (_CRS, 0, NotSerialized)  // _CRS: Current Resource Settings
            {
                Return (ConcatenateResTemplate (MRES, PRES))
            }

            Name (RINF, Package (0x01)
            {
                "MDSS"
            })
            Name (_DOD, Package (0x01)  // _DOD: Display Output Devices
            {
                0x0110
            })
            Device (MON0)
            {
                Name (_ADR, 0x0110)  // _ADR: Address
            }
        }

        Name (I3ST, Zero)
        Name (I7ST, 0x0F)
        Name (I8ST, 0x0F)
        Name (IAST, 0x0F)
        Name (Q2ST, 0x0F)
        Name (P0QP, 0x0F)
        Scope (PCI0.RP00)
        {
            Device (WLAN)
            {
                Name (_ADR, Zero)  // _ADR: Address
                Name (_DEP, Package (0x01)  // _DEP: Dependencies
                {
                    QSMU
                })
            }
        }

        Scope (QPPX)
        {
            Name (WPDC, Package (0x0A)
            {
                "{class: wlan_pdc, ss: rf, res: s3c.v, upval: 916}", 
                "{class: wlan_pdc, ss: rf, res: s3c.v, dwnval: 612}", 
                "{class: wlan_pdc, ss: rf, res: s1c.v, upval: 1316}", 
                "{class: wlan_pdc, ss: rf, res: s1c.v, dwnval: 944}", 
                "{class: wlan_pdc, ss: rf, res: s6c.v, upval: 1864}", 
                "{class: wlan_pdc, ss: rf, res: s6c.v, dwnval: 1820}", 
                "{class: wlan_pdc, ss: bb, res: s2c.v, upval: 976}", 
                "{class: wlan_pdc, ss: bb, res: s2c.v, dwnval: 512}", 
                "{class: wlan_pdc, ss: bb, res: s4i.v, upval: 940}", 
                "{class: wlan_pdc, ss: bb, res: s4i.v, dwnval: 420}"
            })
        }

        Name (DSPB, One)
        Name (ACPF, One)
        Scope (ADSP.ADCM.AUCD)
        {
            Name (MBV2, 0x0A8C)
            Name (WSAP, Zero)
        }

        Name (TDMP, One)
        Name (DSTA, 0x0F)
        Device (TSC1)
        {
            Name (_HID, "NVT36523")  // _HID: Hardware ID
            Name (_UID, Zero)  // _UID: Unique ID
            Name (_DDN, "Novatek NT36523N touchscreen")  // _DDN: DOS Device Name
            Name (_DEP, Package (0x03)  // _DEP: Dependencies
            {
                CLKC, 
                SPI4, 
                GIO0
            })
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                SpiSerialBusV2 (0x0000, PolarityLow, FourWireMode, 0x08,
                    ControllerInitiated, 0x00927C00, ClockPolarityLow,
                    ClockPhaseFirst, "\\_SB.SPI4",
                    0x00, ResourceConsumer, , Exclusive,
                    )
                GpioInt (Edge, ActiveHigh, Exclusive, PullUp, 0x0000,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x00A2
                    }
                GpioIo (Exclusive, PullUp, 0x0000, 0x0320, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x00A1
                    }
            })
            Method (RSTL, 0, NotSerialized)
            {
                Return (Zero)
            }

            Name (PRSC, Package (0x02)
            {
                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO14_B", 
                    0x0C80, 
                    0x07, 
                    "PPP_RESOURCE_ID_BOB1_B"
                }, 

                Package (0x04)
                {
                    "PPP_RESOURCE_ID_LDO12_B", 
                    0x0708, 
                    0x07, 
                    "PPP_RESOURCE_ID_SMPS6_C"
                }
            })
        }

        Scope (I2C8)
        {
            Device (AWL0)
            {
                Name (_HID, "AWIN8846")  // _HID: Hardware ID
                Name (_UID, Zero)  // _UID: Unique ID
                Name (_DDN, "TB321FU left AW88461 amplifier")  // _DDN: DOS Device Name
                Name (_DEP, Package (0x02)  // _DEP: Dependencies
                {
                    I2C8, 
                    GIO0
                })
                Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                {
                    I2cSerialBusV2 (0x0034, ControllerInitiated, 0x00061A80,
                        AddressingMode7Bit, "\\_SB.I2C8",
                        0x00, ResourceConsumer, , Exclusive,
                        )
                    GpioIo (Exclusive, PullNone, 0x0000, 0x00C8, IoRestrictionOutputOnly,
                        "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                        )
                        {   // Pin list
                            0x0078
                        }
                })
            }

            Device (AWR0)
            {
                Name (_HID, "AWIN8846")  // _HID: Hardware ID
                Name (_UID, One)  // _UID: Unique ID
                Name (_DDN, "TB321FU right AW88461 amplifier")  // _DDN: DOS Device Name
                Name (_DEP, Package (0x02)  // _DEP: Dependencies
                {
                    I2C8, 
                    GIO0
                })
                Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                {
                    I2cSerialBusV2 (0x0037, ControllerInitiated, 0x00061A80,
                        AddressingMode7Bit, "\\_SB.I2C8",
                        0x00, ResourceConsumer, , Exclusive,
                        )
                    GpioIo (Exclusive, PullNone, 0x0000, 0x00C8, IoRestrictionOutputOnly,
                        "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                        )
                        {   // Pin list
                            0x0080
                        }
                })
            }
        }

        Scope (GPU0)
        {
            Name (_DEP, Package (0x06)  // _DEP: Dependencies
            {
                CLKC, 
                PEP0, 
                QSMU, 
                GIO0, 
                ^SPMI.PVE8.GPIO, 
                ^IC10.BL00
            })
            Name (PRES, ResourceTemplate ()
            {
                GpioIo (Exclusive, PullNone, 0x0000, 0x0000, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0085
                    }
                GpioIo (Exclusive, PullNone, 0x0000, 0x0000, IoRestrictionOutputOnly,
                    "\\_SB.SPMI.PVE8.GPIO", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0007
                    }
                GpioIo (Exclusive, PullNone, 0x0000, 0x0000, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0048
                    }
                GpioIo (Exclusive, PullNone, 0x0000, 0x0000, IoRestrictionOutputOnly,
                    "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                    )
                    {   // Pin list
                        0x0049
                    }
            })
            Method (_ROM, 2, Serialized)  // _ROM: Read-Only Memory
            {
                Name (PCFG, Buffer (0x0C11)
                {
                    /* 0000 */  0x3C, 0x3F, 0x78, 0x6D, 0x6C, 0x20, 0x76, 0x65,  // <?xml ve
                    /* 0008 */  0x72, 0x73, 0x69, 0x6F, 0x6E, 0x3D, 0x22, 0x31,  // rsion="1
                    /* 0010 */  0x2E, 0x30, 0x22, 0x20, 0x65, 0x6E, 0x63, 0x6F,  // .0" enco
                    /* 0018 */  0x64, 0x69, 0x6E, 0x67, 0x3D, 0x22, 0x75, 0x74,  // ding="ut
                    /* 0020 */  0x66, 0x2D, 0x38, 0x22, 0x3F, 0x3E, 0x0A, 0x3C,  // f-8"?>.<
                    /* 0028 */  0x50, 0x61, 0x6E, 0x65, 0x6C, 0x4E, 0x61, 0x6D,  // PanelNam
                    /* 0030 */  0x65, 0x3E, 0x4E, 0x74, 0x33, 0x36, 0x35, 0x32,  // e>Nt3652
                    /* 0038 */  0x33, 0x20, 0x44, 0x53, 0x49, 0x3C, 0x2F, 0x50,  // 3 DSI</P
                    /* 0040 */  0x61, 0x6E, 0x65, 0x6C, 0x4E, 0x61, 0x6D, 0x65,  // anelName
                    /* 0048 */  0x3E, 0x0A, 0x3C, 0x50, 0x61, 0x6E, 0x65, 0x6C,  // >.<Panel
                    /* 0050 */  0x44, 0x65, 0x73, 0x63, 0x72, 0x69, 0x70, 0x74,  // Descript
                    /* 0058 */  0x69, 0x6F, 0x6E, 0x3E, 0x4E, 0x74, 0x33, 0x36,  // ion>Nt36
                    /* 0060 */  0x35, 0x32, 0x33, 0x20, 0x44, 0x53, 0x49, 0x20,  // 523 DSI 
                    /* 0068 */  0x56, 0x69, 0x64, 0x65, 0x6F, 0x20, 0x4D, 0x6F,  // Video Mo
                    /* 0070 */  0x64, 0x65, 0x20, 0x43, 0x70, 0x68, 0x79, 0x20,  // de Cphy 
                    /* 0078 */  0x50, 0x61, 0x6E, 0x65, 0x6C, 0x20, 0x28, 0x31,  // Panel (1
                    /* 0080 */  0x36, 0x30, 0x30, 0x78, 0x32, 0x35, 0x36, 0x30,  // 600x2560
                    /* 0088 */  0x20, 0x32, 0x34, 0x62, 0x70, 0x70, 0x29, 0x3C,  //  24bpp)<
                    /* 0090 */  0x2F, 0x50, 0x61, 0x6E, 0x65, 0x6C, 0x44, 0x65,  // /PanelDe
                    /* 0098 */  0x73, 0x63, 0x72, 0x69, 0x70, 0x74, 0x69, 0x6F,  // scriptio
                    /* 00A0 */  0x6E, 0x3E, 0x0A, 0x3C, 0x47, 0x72, 0x6F, 0x75,  // n>.<Grou
                    /* 00A8 */  0x70, 0x20, 0x69, 0x64, 0x3D, 0x22, 0x41, 0x63,  // p id="Ac
                    /* 00B0 */  0x74, 0x69, 0x76, 0x65, 0x20, 0x54, 0x69, 0x6D,  // tive Tim
                    /* 00B8 */  0x69, 0x6E, 0x67, 0x22, 0x3E, 0x0A, 0x20, 0x3C,  // ing">. <
                    /* 00C0 */  0x48, 0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74,  // Horizont
                    /* 00C8 */  0x61, 0x6C, 0x41, 0x63, 0x74, 0x69, 0x76, 0x65,  // alActive
                    /* 00D0 */  0x3E, 0x31, 0x36, 0x30, 0x30, 0x3C, 0x2F, 0x48,  // >1600</H
                    /* 00D8 */  0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61,  // orizonta
                    /* 00E0 */  0x6C, 0x41, 0x63, 0x74, 0x69, 0x76, 0x65, 0x3E,  // lActive>
                    /* 00E8 */  0x0A, 0x20, 0x3C, 0x48, 0x6F, 0x72, 0x69, 0x7A,  // . <Horiz
                    /* 00F0 */  0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x46, 0x72, 0x6F,  // ontalFro
                    /* 00F8 */  0x6E, 0x74, 0x50, 0x6F, 0x72, 0x63, 0x68, 0x3E,  // ntPorch>
                    /* 0100 */  0x32, 0x38, 0x33, 0x3C, 0x2F, 0x48, 0x6F, 0x72,  // 283</Hor
                    /* 0108 */  0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x46,  // izontalF
                    /* 0110 */  0x72, 0x6F, 0x6E, 0x74, 0x50, 0x6F, 0x72, 0x63,  // rontPorc
                    /* 0118 */  0x68, 0x3E, 0x0A, 0x20, 0x3C, 0x48, 0x6F, 0x72,  // h>. <Hor
                    /* 0120 */  0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x42,  // izontalB
                    /* 0128 */  0x61, 0x63, 0x6B, 0x50, 0x6F, 0x72, 0x63, 0x68,  // ackPorch
                    /* 0130 */  0x3E, 0x35, 0x34, 0x3C, 0x2F, 0x48, 0x6F, 0x72,  // >54</Hor
                    /* 0138 */  0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x42,  // izontalB
                    /* 0140 */  0x61, 0x63, 0x6B, 0x50, 0x6F, 0x72, 0x63, 0x68,  // ackPorch
                    /* 0148 */  0x3E, 0x0A, 0x20, 0x3C, 0x48, 0x6F, 0x72, 0x69,  // >. <Hori
                    /* 0150 */  0x7A, 0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x53, 0x79,  // zontalSy
                    /* 0158 */  0x6E, 0x63, 0x50, 0x75, 0x6C, 0x73, 0x65, 0x3E,  // ncPulse>
                    /* 0160 */  0x32, 0x30, 0x3C, 0x2F, 0x48, 0x6F, 0x72, 0x69,  // 20</Hori
                    /* 0168 */  0x7A, 0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x53, 0x79,  // zontalSy
                    /* 0170 */  0x6E, 0x63, 0x50, 0x75, 0x6C, 0x73, 0x65, 0x3E,  // ncPulse>
                    /* 0178 */  0x0A, 0x20, 0x3C, 0x48, 0x6F, 0x72, 0x69, 0x7A,  // . <Horiz
                    /* 0180 */  0x6F, 0x6E, 0x74, 0x61, 0x6C, 0x53, 0x79, 0x6E,  // ontalSyn
                    /* 0188 */  0x63, 0x53, 0x6B, 0x65, 0x77, 0x3E, 0x30, 0x3C,  // cSkew>0<
                    /* 0190 */  0x2F, 0x48, 0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E,  // /Horizon
                    /* 0198 */  0x74, 0x61, 0x6C, 0x53, 0x79, 0x6E, 0x63, 0x53,  // talSyncS
                    /* 01A0 */  0x6B, 0x65, 0x77, 0x3E, 0x0A, 0x20, 0x3C, 0x48,  // kew>. <H
                    /* 01A8 */  0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61,  // orizonta
                    /* 01B0 */  0x6C, 0x4C, 0x65, 0x66, 0x74, 0x42, 0x6F, 0x72,  // lLeftBor
                    /* 01B8 */  0x64, 0x65, 0x72, 0x3E, 0x30, 0x3C, 0x2F, 0x48,  // der>0</H
                    /* 01C0 */  0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61,  // orizonta
                    /* 01C8 */  0x6C, 0x4C, 0x65, 0x66, 0x74, 0x42, 0x6F, 0x72,  // lLeftBor
                    /* 01D0 */  0x64, 0x65, 0x72, 0x3E, 0x0A, 0x20, 0x3C, 0x48,  // der>. <H
                    /* 01D8 */  0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74, 0x61,  // orizonta
                    /* 01E0 */  0x6C, 0x52, 0x69, 0x67, 0x68, 0x74, 0x42, 0x6F,  // lRightBo
                    /* 01E8 */  0x72, 0x64, 0x65, 0x72, 0x3E, 0x30, 0x3C, 0x2F,  // rder>0</
                    /* 01F0 */  0x48, 0x6F, 0x72, 0x69, 0x7A, 0x6F, 0x6E, 0x74,  // Horizont
                    /* 01F8 */  0x61, 0x6C, 0x52, 0x69, 0x67, 0x68, 0x74, 0x42,  // alRightB
                    /* 0200 */  0x6F, 0x72, 0x64, 0x65, 0x72, 0x3E, 0x0A, 0x20,  // order>. 
                    /* 0208 */  0x3C, 0x56, 0x65, 0x72, 0x74, 0x69, 0x63, 0x61,  // <Vertica
                    /* 0210 */  0x6C, 0x41, 0x63, 0x74, 0x69, 0x76, 0x65, 0x3E,  // lActive>
                    /* 0218 */  0x32, 0x35, 0x36, 0x30, 0x3C, 0x2F, 0x56, 0x65,  // 2560</Ve
                    /* 0220 */  0x72, 0x74, 0x69, 0x63, 0x61, 0x6C, 0x41, 0x63,  // rticalAc
                    /* 0228 */  0x74, 0x69, 0x76, 0x65, 0x3E, 0x0A, 0x20, 0x3C,  // tive>. <
                    /* 0230 */  0x56, 0x65, 0x72, 0x74, 0x69, 0x63, 0x61, 0x6C,  // Vertical
                    /* 0238 */  0x46, 0x72, 0x6F, 0x6E, 0x74, 0x50, 0x6F, 0x72,  // FrontPor
                    /* 0240 */  0x63, 0x68, 0x3E, 0x33, 0x30, 0x3C, 0x2F, 0x56,  // ch>30</V
                    /* 0248 */  0x65, 0x72, 0x74, 0x69, 0x63, 0x61, 0x6C, 0x46,  // erticalF
                    /* 0250 */  0x72, 0x6F, 0x6E, 0x74, 0x50, 0x6F, 0x72, 0x63,  // rontPorc
                    /* 0258 */  0x68, 0x3E, 0x0A, 0x20, 0x3C, 0x56, 0x65, 0x72,  // h>. <Ver
                    /* 0260 */  0x74, 0x69, 0x63, 0x61, 0x6C, 0x42, 0x61, 0x63,  // ticalBac
                    /* 0268 */  0x6B, 0x50, 0x6F, 0x72, 0x63, 0x68, 0x3E, 0x32,  // kPorch>2
                    /* 0270 */  0x35, 0x36, 0x3C, 0x2F, 0x56, 0x65, 0x72, 0x74,  // 56</Vert
                    /* 0278 */  0x69, 0x63, 0x61, 0x6C, 0x42, 0x61, 0x63, 0x6B,  // icalBack
                    /* 0280 */  0x50, 0x6F, 0x72, 0x63, 0x68, 0x3E, 0x0A, 0x20,  // Porch>. 
                    /* 0288 */  0x3C, 0x56, 0x65, 0x72, 0x74, 0x69, 0x63, 0x61,  // <Vertica
                    /* 0290 */  0x6C, 0x53, 0x79, 0x6E, 0x63, 0x50, 0x75, 0x6C,  // lSyncPul
                    /* 0298 */  0x73, 0x65, 0x3E, 0x34, 0x3C, 0x2F, 0x56, 0x65,  // se>4</Ve
                    /* 02A0 */  0x72, 0x74, 0x69, 0x63, 0x61, 0x6C, 0x53, 0x79,  // rticalSy
                    /* 02A8 */  0x6E, 0x63, 0x50, 0x75, 0x6C, 0x73, 0x65, 0x3E,  // ncPulse>
                    /* 02B0 */  0x0A, 0x20, 0x3C, 0x56, 0x65, 0x72, 0x74, 0x69,  // . <Verti
                    /* 02B8 */  0x63, 0x61, 0x6C, 0x53, 0x79, 0x6E, 0x63, 0x53,  // calSyncS
                    /* 02C0 */  0x6B, 0x65, 0x77, 0x3E, 0x30, 0x3C, 0x2F, 0x56,  // kew>0</V
                    /* 02C8 */  0x65, 0x72, 0x74, 0x69, 0x63, 0x61, 0x6C, 0x53,  // erticalS
                    /* 02D0 */  0x79, 0x6E, 0x63, 0x53, 0x6B, 0x65, 0x77, 0x3E,  // yncSkew>
                    /* 02D8 */  0x0A, 0x20, 0x3C, 0x56, 0x65, 0x72, 0x74, 0x69,  // . <Verti
                    /* 02E0 */  0x63, 0x61, 0x6C, 0x54, 0x6F, 0x70, 0x42, 0x6F,  // calTopBo
                    /* 02E8 */  0x72, 0x64, 0x65, 0x72, 0x3E, 0x30, 0x3C, 0x2F,  // rder>0</
                    /* 02F0 */  0x56, 0x65, 0x72, 0x74, 0x69, 0x63, 0x61, 0x6C,  // Vertical
                    /* 02F8 */  0x54, 0x6F, 0x70, 0x42, 0x6F, 0x72, 0x64, 0x65,  // TopBorde
                    /* 0300 */  0x72, 0x3E, 0x0A, 0x20, 0x3C, 0x56, 0x65, 0x72,  // r>. <Ver
                    /* 0308 */  0x74, 0x69, 0x63, 0x61, 0x6C, 0x42, 0x6F, 0x74,  // ticalBot
                    /* 0310 */  0x74, 0x6F, 0x6D, 0x42, 0x6F, 0x72, 0x64, 0x65,  // tomBorde
                    /* 0318 */  0x72, 0x3E, 0x30, 0x3C, 0x2F, 0x56, 0x65, 0x72,  // r>0</Ver
                    /* 0320 */  0x74, 0x69, 0x63, 0x61, 0x6C, 0x42, 0x6F, 0x74,  // ticalBot
                    /* 0328 */  0x74, 0x6F, 0x6D, 0x42, 0x6F, 0x72, 0x64, 0x65,  // tomBorde
                    /* 0330 */  0x72, 0x3E, 0x0A, 0x20, 0x3C, 0x49, 0x6E, 0x76,  // r>. <Inv
                    /* 0338 */  0x65, 0x72, 0x74, 0x44, 0x61, 0x74, 0x61, 0x50,  // ertDataP
                    /* 0340 */  0x6F, 0x6C, 0x61, 0x72, 0x69, 0x74, 0x79, 0x3E,  // olarity>
                    /* 0348 */  0x46, 0x61, 0x6C, 0x73, 0x65, 0x3C, 0x2F, 0x49,  // False</I
                    /* 0350 */  0x6E, 0x76, 0x65, 0x72, 0x74, 0x44, 0x61, 0x74,  // nvertDat
                    /* 0358 */  0x61, 0x50, 0x6F, 0x6C, 0x61, 0x72, 0x69, 0x74,  // aPolarit
                    /* 0360 */  0x79, 0x3E, 0x0A, 0x20, 0x3C, 0x49, 0x6E, 0x76,  // y>. <Inv
                    /* 0368 */  0x65, 0x72, 0x74, 0x56, 0x73, 0x79, 0x6E, 0x63,  // ertVsync
                    /* 0370 */  0x50, 0x6F, 0x6C, 0x61, 0x69, 0x72, 0x74, 0x79,  // Polairty
                    /* 0378 */  0x3E, 0x46, 0x61, 0x6C, 0x73, 0x65, 0x3C, 0x2F,  // >False</
                    /* 0380 */  0x49, 0x6E, 0x76, 0x65, 0x72, 0x74, 0x56, 0x73,  // InvertVs
                    /* 0388 */  0x79, 0x6E, 0x63, 0x50, 0x6F, 0x6C, 0x61, 0x69,  // yncPolai
                    /* 0390 */  0x72, 0x74, 0x79, 0x3E, 0x0A, 0x20, 0x3C, 0x49,  // rty>. <I
                    /* 0398 */  0x6E, 0x76, 0x65, 0x72, 0x74, 0x48, 0x73, 0x79,  // nvertHsy
                    /* 03A0 */  0x6E, 0x63, 0x50, 0x6F, 0x6C, 0x61, 0x72, 0x69,  // ncPolari
                    /* 03A8 */  0x74, 0x79, 0x3E, 0x46, 0x61, 0x6C, 0x73, 0x65,  // ty>False
                    /* 03B0 */  0x3C, 0x2F, 0x49, 0x6E, 0x76, 0x65, 0x72, 0x74,  // </Invert
                    /* 03B8 */  0x48, 0x73, 0x79, 0x6E, 0x63, 0x50, 0x6F, 0x6C,  // HsyncPol
                    /* 03C0 */  0x61, 0x72, 0x69, 0x74, 0x79, 0x3E, 0x0A, 0x20,  // arity>. 
                    /* 03C8 */  0x3C, 0x42, 0x6F, 0x72, 0x64, 0x65, 0x72, 0x43,  // <BorderC
                    /* 03D0 */  0x6F, 0x6C, 0x6F, 0x72, 0x3E, 0x30, 0x78, 0x30,  // olor>0x0
                    /* 03D8 */  0x3C, 0x2F, 0x42, 0x6F, 0x72, 0x64, 0x65, 0x72,  // </Border
                    /* 03E0 */  0x43, 0x6F, 0x6C, 0x6F, 0x72, 0x3E, 0x0A, 0x3C,  // Color>.<
                    /* 03E8 */  0x2F, 0x47, 0x72, 0x6F, 0x75, 0x70, 0x3E, 0x0A,  // /Group>.
                    /* 03F0 */  0x3C, 0x47, 0x72, 0x6F, 0x75, 0x70, 0x20, 0x69,  // <Group i
                    /* 03F8 */  0x64, 0x3D, 0x22, 0x44, 0x69, 0x73, 0x70, 0x6C,  // d="Displ
                    /* 0400 */  0x61, 0x79, 0x20, 0x49, 0x6E, 0x74, 0x65, 0x72,  // ay Inter
                    /* 0408 */  0x66, 0x61, 0x63, 0x65, 0x22, 0x3E, 0x0A, 0x20,  // face">. 
                    /* 0410 */  0x3C, 0x49, 0x6E, 0x74, 0x65, 0x72, 0x66, 0x61,  // <Interfa
                    /* 0418 */  0x63, 0x65, 0x54, 0x79, 0x70, 0x65, 0x3E, 0x38,  // ceType>8
                    /* 0420 */  0x3C, 0x2F, 0x49, 0x6E, 0x74, 0x65, 0x72, 0x66,  // </Interf
                    /* 0428 */  0x61, 0x63, 0x65, 0x54, 0x79, 0x70, 0x65, 0x3E,  // aceType>
                    /* 0430 */  0x0A, 0x20, 0x3C, 0x49, 0x6E, 0x74, 0x65, 0x72,  // . <Inter
                    /* 0438 */  0x66, 0x61, 0x63, 0x65, 0x43, 0x6F, 0x6C, 0x6F,  // faceColo
                    /* 0440 */  0x72, 0x46, 0x6F, 0x72, 0x6D, 0x61, 0x74, 0x3E,  // rFormat>
                    /* 0448 */  0x33, 0x3C, 0x2F, 0x49, 0x6E, 0x74, 0x65, 0x72,  // 3</Inter
                    /* 0450 */  0x66, 0x61, 0x63, 0x65, 0x43, 0x6F, 0x6C, 0x6F,  // faceColo
                    /* 0458 */  0x72, 0x46, 0x6F, 0x72, 0x6D, 0x61, 0x74, 0x3E,  // rFormat>
                    /* 0460 */  0x0A, 0x3C, 0x2F, 0x47, 0x72, 0x6F, 0x75, 0x70,  // .</Group
                    /* 0468 */  0x3E, 0x0A, 0x3C, 0x47, 0x72, 0x6F, 0x75, 0x70,  // >.<Group
                    /* 0470 */  0x20, 0x69, 0x64, 0x3D, 0x22, 0x44, 0x53, 0x49,  //  id="DSI
                    /* 0478 */  0x20, 0x49, 0x6E, 0x74, 0x65, 0x72, 0x66, 0x61,  //  Interfa
                    /* 0480 */  0x63, 0x65, 0x22, 0x3E, 0x0A, 0x20, 0x3C, 0x44,  // ce">. <D
                    /* 0488 */  0x53, 0x49, 0x43, 0x68, 0x61, 0x6E, 0x6E, 0x65,  // SIChanne
                    /* 0490 */  0x6C, 0x49, 0x64, 0x3E, 0x31, 0x3C, 0x2F, 0x44,  // lId>1</D
                    /* 0498 */  0x53, 0x49, 0x43, 0x68, 0x61, 0x6E, 0x6E, 0x65,  // SIChanne
                    /* 04A0 */  0x6C, 0x49, 0x64, 0x3E, 0x0A, 0x20, 0x3C, 0x44,  // lId>. <D
                    /* 04A8 */  0x53, 0x49, 0x56, 0x69, 0x72, 0x74, 0x75, 0x61,  // SIVirtua
                    /* 04B0 */  0x6C, 0x49, 0x64, 0x3E, 0x30, 0x3C, 0x2F, 0x44,  // lId>0</D
                    /* 04B8 */  0x53, 0x49, 0x56, 0x69, 0x72, 0x74, 0x75, 0x61,  // SIVirtua
                    /* 04C0 */  0x6C, 0x49, 0x64, 0x3E, 0x0A, 0x20, 0x3C, 0x44,  // lId>. <D
                    /* 04C8 */  0x53, 0x49, 0x43, 0x6F, 0x6C, 0x6F, 0x72, 0x46,  // SIColorF
                    /* 04D0 */  0x6F, 0x72, 0x6D, 0x61, 0x74, 0x3E, 0x33, 0x36,  // ormat>36
                    /* 04D8 */  0x3C, 0x2F, 0x44, 0x53, 0x49, 0x43, 0x6F, 0x6C,  // </DSICol
                    /* 04E0 */  0x6F, 0x72, 0x46, 0x6F, 0x72, 0x6D, 0x61, 0x74,  // orFormat
                    /* 04E8 */  0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49, 0x54,  // >. <DSIT
                    /* 04F0 */  0x72, 0x61, 0x66, 0x66, 0x69, 0x63, 0x4D, 0x6F,  // rafficMo
                    /* 04F8 */  0x64, 0x65, 0x3E, 0x32, 0x3C, 0x2F, 0x44, 0x53,  // de>2</DS
                    /* 0500 */  0x49, 0x54, 0x72, 0x61, 0x66, 0x66, 0x69, 0x63,  // ITraffic
                    /* 0508 */  0x4D, 0x6F, 0x64, 0x65, 0x3E, 0x0A, 0x20, 0x3C,  // Mode>. <
                    /* 0510 */  0x44, 0x53, 0x49, 0x43, 0x50, 0x68, 0x79, 0x4D,  // DSICPhyM
                    /* 0518 */  0x6F, 0x64, 0x65, 0x3E, 0x54, 0x72, 0x75, 0x65,  // ode>True
                    /* 0520 */  0x3C, 0x2F, 0x44, 0x53, 0x49, 0x43, 0x50, 0x68,  // </DSICPh
                    /* 0528 */  0x79, 0x4D, 0x6F, 0x64, 0x65, 0x3E, 0x0A, 0x20,  // yMode>. 
                    /* 0530 */  0x3C, 0x44, 0x53, 0x49, 0x44, 0x53, 0x43, 0x45,  // <DSIDSCE
                    /* 0538 */  0x6E, 0x61, 0x62, 0x6C, 0x65, 0x3E, 0x54, 0x72,  // nable>Tr
                    /* 0540 */  0x75, 0x65, 0x3C, 0x2F, 0x44, 0x53, 0x49, 0x44,  // ue</DSID
                    /* 0548 */  0x53, 0x43, 0x45, 0x6E, 0x61, 0x62, 0x6C, 0x65,  // SCEnable
                    /* 0550 */  0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49, 0x44,  // >. <DSID
                    /* 0558 */  0x53, 0x43, 0x4D, 0x61, 0x6A, 0x6F, 0x72, 0x3E,  // SCMajor>
                    /* 0560 */  0x31, 0x3C, 0x2F, 0x44, 0x53, 0x49, 0x44, 0x53,  // 1</DSIDS
                    /* 0568 */  0x43, 0x4D, 0x61, 0x6A, 0x6F, 0x72, 0x3E, 0x0A,  // CMajor>.
                    /* 0570 */  0x20, 0x3C, 0x44, 0x53, 0x49, 0x44, 0x53, 0x43,  //  <DSIDSC
                    /* 0578 */  0x4D, 0x69, 0x6E, 0x6F, 0x72, 0x3E, 0x31, 0x3C,  // Minor>1<
                    /* 0580 */  0x2F, 0x44, 0x53, 0x49, 0x44, 0x53, 0x43, 0x4D,  // /DSIDSCM
                    /* 0588 */  0x69, 0x6E, 0x6F, 0x72, 0x3E, 0x0A, 0x20, 0x3C,  // inor>. <
                    /* 0590 */  0x44, 0x53, 0x49, 0x44, 0x53, 0x43, 0x53, 0x63,  // DSIDSCSc
                    /* 0598 */  0x72, 0x3E, 0x30, 0x3C, 0x2F, 0x44, 0x53, 0x49,  // r>0</DSI
                    /* 05A0 */  0x44, 0x53, 0x43, 0x53, 0x63, 0x72, 0x3E, 0x0A,  // DSCScr>.
                    /* 05A8 */  0x20, 0x3C, 0x44, 0x53, 0x49, 0x44, 0x53, 0x43,  //  <DSIDSC
                    /* 05B0 */  0x50, 0x72, 0x6F, 0x66, 0x69, 0x6C, 0x65, 0x49,  // ProfileI
                    /* 05B8 */  0x44, 0x3E, 0x34, 0x3C, 0x2F, 0x44, 0x53, 0x49,  // D>4</DSI
                    /* 05C0 */  0x44, 0x53, 0x43, 0x50, 0x72, 0x6F, 0x66, 0x69,  // DSCProfi
                    /* 05C8 */  0x6C, 0x65, 0x49, 0x44, 0x3E, 0x0A, 0x20, 0x3C,  // leID>. <
                    /* 05D0 */  0x44, 0x53, 0x49, 0x44, 0x53, 0x43, 0x53, 0x6C,  // DSIDSCSl
                    /* 05D8 */  0x69, 0x63, 0x65, 0x57, 0x69, 0x64, 0x74, 0x68,  // iceWidth
                    /* 05E0 */  0x3E, 0x38, 0x30, 0x30, 0x3C, 0x2F, 0x44, 0x53,  // >800</DS
                    /* 05E8 */  0x49, 0x44, 0x53, 0x43, 0x53, 0x6C, 0x69, 0x63,  // IDSCSlic
                    /* 05F0 */  0x65, 0x57, 0x69, 0x64, 0x74, 0x68, 0x3E, 0x0A,  // eWidth>.
                    /* 05F8 */  0x20, 0x3C, 0x44, 0x53, 0x49, 0x44, 0x53, 0x43,  //  <DSIDSC
                    /* 0600 */  0x53, 0x6C, 0x69, 0x63, 0x65, 0x48, 0x65, 0x69,  // SliceHei
                    /* 0608 */  0x67, 0x68, 0x74, 0x3E, 0x32, 0x30, 0x3C, 0x2F,  // ght>20</
                    /* 0610 */  0x44, 0x53, 0x49, 0x44, 0x53, 0x43, 0x53, 0x6C,  // DSIDSCSl
                    /* 0618 */  0x69, 0x63, 0x65, 0x48, 0x65, 0x69, 0x67, 0x68,  // iceHeigh
                    /* 0620 */  0x74, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // t>. <DSI
                    /* 0628 */  0x44, 0x53, 0x43, 0x53, 0x6C, 0x69, 0x63, 0x65,  // DSCSlice
                    /* 0630 */  0x50, 0x65, 0x72, 0x50, 0x61, 0x63, 0x6B, 0x65,  // PerPacke
                    /* 0638 */  0x74, 0x3E, 0x32, 0x3C, 0x2F, 0x44, 0x53, 0x49,  // t>2</DSI
                    /* 0640 */  0x44, 0x53, 0x43, 0x53, 0x6C, 0x69, 0x63, 0x65,  // DSCSlice
                    /* 0648 */  0x50, 0x65, 0x72, 0x50, 0x61, 0x63, 0x6B, 0x65,  // PerPacke
                    /* 0650 */  0x74, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // t>. <DSI
                    /* 0658 */  0x4C, 0x61, 0x6E, 0x65, 0x73, 0x3E, 0x33, 0x3C,  // Lanes>3<
                    /* 0660 */  0x2F, 0x44, 0x53, 0x49, 0x4C, 0x61, 0x6E, 0x65,  // /DSILane
                    /* 0668 */  0x73, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // s>. <DSI
                    /* 0670 */  0x48, 0x73, 0x61, 0x48, 0x73, 0x65, 0x41, 0x66,  // HsaHseAf
                    /* 0678 */  0x74, 0x65, 0x72, 0x56, 0x73, 0x56, 0x65, 0x3E,  // terVsVe>
                    /* 0680 */  0x46, 0x61, 0x6C, 0x73, 0x65, 0x3C, 0x2F, 0x44,  // False</D
                    /* 0688 */  0x53, 0x49, 0x48, 0x73, 0x61, 0x48, 0x73, 0x65,  // SIHsaHse
                    /* 0690 */  0x41, 0x66, 0x74, 0x65, 0x72, 0x56, 0x73, 0x56,  // AfterVsV
                    /* 0698 */  0x65, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // e>. <DSI
                    /* 06A0 */  0x4C, 0x6F, 0x77, 0x50, 0x6F, 0x77, 0x65, 0x72,  // LowPower
                    /* 06A8 */  0x4D, 0x6F, 0x64, 0x65, 0x49, 0x6E, 0x48, 0x46,  // ModeInHF
                    /* 06B0 */  0x50, 0x3E, 0x46, 0x61, 0x6C, 0x73, 0x65, 0x3C,  // P>False<
                    /* 06B8 */  0x2F, 0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50,  // /DSILowP
                    /* 06C0 */  0x6F, 0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65,  // owerMode
                    /* 06C8 */  0x49, 0x6E, 0x48, 0x46, 0x50, 0x3E, 0x0A, 0x20,  // InHFP>. 
                    /* 06D0 */  0x3C, 0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50,  // <DSILowP
                    /* 06D8 */  0x6F, 0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65,  // owerMode
                    /* 06E0 */  0x49, 0x6E, 0x48, 0x42, 0x50, 0x3E, 0x46, 0x61,  // InHBP>Fa
                    /* 06E8 */  0x6C, 0x73, 0x65, 0x3C, 0x2F, 0x44, 0x53, 0x49,  // lse</DSI
                    /* 06F0 */  0x4C, 0x6F, 0x77, 0x50, 0x6F, 0x77, 0x65, 0x72,  // LowPower
                    /* 06F8 */  0x4D, 0x6F, 0x64, 0x65, 0x49, 0x6E, 0x48, 0x42,  // ModeInHB
                    /* 0700 */  0x50, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // P>. <DSI
                    /* 0708 */  0x4C, 0x6F, 0x77, 0x50, 0x6F, 0x77, 0x65, 0x72,  // LowPower
                    /* 0710 */  0x4D, 0x6F, 0x64, 0x65, 0x49, 0x6E, 0x48, 0x53,  // ModeInHS
                    /* 0718 */  0x41, 0x3E, 0x46, 0x61, 0x6C, 0x73, 0x65, 0x3C,  // A>False<
                    /* 0720 */  0x2F, 0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50,  // /DSILowP
                    /* 0728 */  0x6F, 0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65,  // owerMode
                    /* 0730 */  0x49, 0x6E, 0x48, 0x53, 0x41, 0x3E, 0x0A, 0x20,  // InHSA>. 
                    /* 0738 */  0x3C, 0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50,  // <DSILowP
                    /* 0740 */  0x6F, 0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65,  // owerMode
                    /* 0748 */  0x49, 0x6E, 0x42, 0x4C, 0x4C, 0x50, 0x45, 0x4F,  // InBLLPEO
                    /* 0750 */  0x46, 0x3E, 0x54, 0x72, 0x75, 0x65, 0x3C, 0x2F,  // F>True</
                    /* 0758 */  0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50, 0x6F,  // DSILowPo
                    /* 0760 */  0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65, 0x49,  // werModeI
                    /* 0768 */  0x6E, 0x42, 0x4C, 0x4C, 0x50, 0x45, 0x4F, 0x46,  // nBLLPEOF
                    /* 0770 */  0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49, 0x4C,  // >. <DSIL
                    /* 0778 */  0x6F, 0x77, 0x50, 0x6F, 0x77, 0x65, 0x72, 0x4D,  // owPowerM
                    /* 0780 */  0x6F, 0x64, 0x65, 0x49, 0x6E, 0x42, 0x4C, 0x4C,  // odeInBLL
                    /* 0788 */  0x50, 0x3E, 0x54, 0x72, 0x75, 0x65, 0x3C, 0x2F,  // P>True</
                    /* 0790 */  0x44, 0x53, 0x49, 0x4C, 0x6F, 0x77, 0x50, 0x6F,  // DSILowPo
                    /* 0798 */  0x77, 0x65, 0x72, 0x4D, 0x6F, 0x64, 0x65, 0x49,  // werModeI
                    /* 07A0 */  0x6E, 0x42, 0x4C, 0x4C, 0x50, 0x3E, 0x0A, 0x20,  // nBLLP>. 
                    /* 07A8 */  0x3C, 0x44, 0x53, 0x49, 0x52, 0x65, 0x66, 0x72,  // <DSIRefr
                    /* 07B0 */  0x65, 0x73, 0x68, 0x52, 0x61, 0x74, 0x65, 0x3E,  // eshRate>
                    /* 07B8 */  0x30, 0x78, 0x37, 0x38, 0x30, 0x30, 0x30, 0x30,  // 0x780000
                    /* 07C0 */  0x3C, 0x2F, 0x44, 0x53, 0x49, 0x52, 0x65, 0x66,  // </DSIRef
                    /* 07C8 */  0x72, 0x65, 0x73, 0x68, 0x52, 0x61, 0x74, 0x65,  // reshRate
                    /* 07D0 */  0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49, 0x50,  // >. <DSIP
                    /* 07D8 */  0x61, 0x63, 0x6B, 0x65, 0x74, 0x54, 0x72, 0x61,  // acketTra
                    /* 07E0 */  0x6E, 0x73, 0x66, 0x65, 0x72, 0x48, 0x53, 0x3E,  // nsferHS>
                    /* 07E8 */  0x54, 0x72, 0x75, 0x65, 0x3C, 0x2F, 0x44, 0x53,  // True</DS
                    /* 07F0 */  0x49, 0x50, 0x61, 0x63, 0x6B, 0x65, 0x74, 0x54,  // IPacketT
                    /* 07F8 */  0x72, 0x61, 0x6E, 0x73, 0x66, 0x65, 0x72, 0x48,  // ransferH
                    /* 0800 */  0x53, 0x3E, 0x0A, 0x20, 0x3C, 0x44, 0x53, 0x49,  // S>. <DSI
                    /* 0808 */  0x4C, 0x50, 0x31, 0x31, 0x41, 0x74, 0x49, 0x6E,  // LP11AtIn
                    /* 0810 */  0x69, 0x74, 0x3E, 0x54, 0x72, 0x75, 0x65, 0x3C,  // it>True<
                    /* 0818 */  0x2F, 0x44, 0x53, 0x49, 0x4C, 0x50, 0x31, 0x31,  // /DSILP11
                    /* 0820 */  0x41, 0x74, 0x49, 0x6E, 0x69, 0x74, 0x3E, 0x0A,  // AtInit>.
                    /* 0828 */  0x20, 0x3C, 0x44, 0x53, 0x49, 0x43, 0x6F, 0x6E,  //  <DSICon
                    /* 0830 */  0x74, 0x72, 0x6F, 0x6C, 0x6C, 0x65, 0x72, 0x4D,  // trollerM
                    /* 0838 */  0x61, 0x70, 0x70, 0x69, 0x6E, 0x67, 0x3E, 0x0A,  // apping>.
                    /* 0840 */  0x20, 0x20, 0x30, 0x30, 0x20, 0x30, 0x31, 0x0A,  //   00 01.
                    /* 0848 */  0x20, 0x3C, 0x2F, 0x44, 0x53, 0x49, 0x43, 0x6F,  //  </DSICo
                    /* 0850 */  0x6E, 0x74, 0x72, 0x6F, 0x6C, 0x6C, 0x65, 0x72,  // ntroller
                    /* 0858 */  0x4D, 0x61, 0x70, 0x70, 0x69, 0x6E, 0x67, 0x3E,  // Mapping>
                    /* 0860 */  0x0A, 0x3C, 0x2F, 0x47, 0x72, 0x6F, 0x75, 0x70,  // .</Group
                    /* 0868 */  0x3E, 0x0A, 0x3C, 0x44, 0x53, 0x49, 0x49, 0x6E,  // >.<DSIIn
                    /* 0870 */  0x69, 0x74, 0x53, 0x65, 0x71, 0x75, 0x65, 0x6E,  // itSequen
                    /* 0878 */  0x63, 0x65, 0x3E, 0x0A, 0x20, 0x20, 0x46, 0x44,  // ce>.  FD
                    /* 0880 */  0x20, 0x30, 0x33, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  03.  39
                    /* 0888 */  0x20, 0x46, 0x46, 0x20, 0x31, 0x30, 0x0A, 0x20,  //  FF 10. 
                    /* 0890 */  0x20, 0x33, 0x39, 0x20, 0x46, 0x42, 0x20, 0x30,  //  39 FB 0
                    /* 0898 */  0x31, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x46,  // 1.  39 F
                    /* 08A0 */  0x30, 0x20, 0x41, 0x41, 0x0A, 0x20, 0x20, 0x33,  // 0 AA.  3
                    /* 08A8 */  0x39, 0x20, 0x46, 0x31, 0x20, 0x35, 0x35, 0x0A,  // 9 F1 55.
                    /* 08B0 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x32, 0x20,  //   39 F2 
                    /* 08B8 */  0x39, 0x39, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // 99.  39 
                    /* 08C0 */  0x46, 0x46, 0x20, 0x32, 0x35, 0x0A, 0x20, 0x20,  // FF 25.  
                    /* 08C8 */  0x33, 0x39, 0x20, 0x30, 0x46, 0x20, 0x32, 0x30,  // 39 0F 20
                    /* 08D0 */  0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x46,  // .  39 FF
                    /* 08D8 */  0x20, 0x32, 0x37, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  27.  39
                    /* 08E0 */  0x20, 0x46, 0x42, 0x20, 0x30, 0x31, 0x0A, 0x20,  //  FB 01. 
                    /* 08E8 */  0x20, 0x33, 0x39, 0x20, 0x44, 0x30, 0x20, 0x30,  //  39 D0 0
                    /* 08F0 */  0x31, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x44,  // 1.  39 D
                    /* 08F8 */  0x31, 0x20, 0x35, 0x34, 0x0A, 0x20, 0x20, 0x33,  // 1 54.  3
                    /* 0900 */  0x39, 0x20, 0x44, 0x45, 0x20, 0x30, 0x33, 0x0A,  // 9 DE 03.
                    /* 0908 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x44, 0x46, 0x20,  //   39 DF 
                    /* 0910 */  0x30, 0x32, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // 02.  39 
                    /* 0918 */  0x46, 0x46, 0x20, 0x44, 0x30, 0x0A, 0x20, 0x20,  // FF D0.  
                    /* 0920 */  0x33, 0x39, 0x20, 0x46, 0x42, 0x20, 0x30, 0x31,  // 39 FB 01
                    /* 0928 */  0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x30, 0x30,  // .  39 00
                    /* 0930 */  0x20, 0x33, 0x30, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  30.  39
                    /* 0938 */  0x20, 0x30, 0x39, 0x20, 0x45, 0x45, 0x0A, 0x20,  //  09 EE. 
                    /* 0940 */  0x20, 0x33, 0x39, 0x20, 0x31, 0x43, 0x20, 0x39,  //  39 1C 9
                    /* 0948 */  0x39, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x31,  // 9.  39 1
                    /* 0950 */  0x44, 0x20, 0x30, 0x39, 0x0A, 0x20, 0x20, 0x33,  // D 09.  3
                    /* 0958 */  0x39, 0x20, 0x46, 0x46, 0x20, 0x46, 0x30, 0x0A,  // 9 FF F0.
                    /* 0960 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x42, 0x20,  //   39 FB 
                    /* 0968 */  0x30, 0x31, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // 01.  39 
                    /* 0970 */  0x32, 0x34, 0x20, 0x30, 0x32, 0x0A, 0x20, 0x20,  // 24 02.  
                    /* 0978 */  0x33, 0x39, 0x20, 0x46, 0x46, 0x20, 0x32, 0x35,  // 39 FF 25
                    /* 0980 */  0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x42,  // .  39 FB
                    /* 0988 */  0x20, 0x30, 0x31, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  01.  39
                    /* 0990 */  0x20, 0x31, 0x37, 0x20, 0x43, 0x46, 0x0A, 0x20,  //  17 CF. 
                    /* 0998 */  0x20, 0x33, 0x39, 0x20, 0x31, 0x39, 0x20, 0x31,  //  39 19 1
                    /* 09A0 */  0x46, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x31,  // F.  39 1
                    /* 09A8 */  0x42, 0x20, 0x35, 0x42, 0x0A, 0x20, 0x20, 0x33,  // B 5B.  3
                    /* 09B0 */  0x39, 0x20, 0x31, 0x43, 0x20, 0x46, 0x30, 0x0A,  // 9 1C F0.
                    /* 09B8 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x32, 0x20,  //   39 F2 
                    /* 09C0 */  0x30, 0x30, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // 00.  39 
                    /* 09C8 */  0x46, 0x33, 0x20, 0x30, 0x30, 0x0A, 0x20, 0x20,  // F3 00.  
                    /* 09D0 */  0x33, 0x39, 0x20, 0x46, 0x46, 0x20, 0x31, 0x30,  // 39 FF 10
                    /* 09D8 */  0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x42,  // .  39 FB
                    /* 09E0 */  0x20, 0x30, 0x31, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  01.  39
                    /* 09E8 */  0x20, 0x33, 0x35, 0x20, 0x30, 0x30, 0x0A, 0x20,  //  35 00. 
                    /* 09F0 */  0x20, 0x33, 0x39, 0x20, 0x35, 0x31, 0x20, 0x30,  //  39 51 0
                    /* 09F8 */  0x37, 0x20, 0x46, 0x46, 0x0A, 0x20, 0x20, 0x33,  // 7 FF.  3
                    /* 0A00 */  0x39, 0x20, 0x35, 0x33, 0x20, 0x32, 0x43, 0x0A,  // 9 53 2C.
                    /* 0A08 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x35, 0x35, 0x20,  //   39 55 
                    /* 0A10 */  0x30, 0x30, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // 00.  39 
                    /* 0A18 */  0x39, 0x30, 0x20, 0x30, 0x33, 0x0A, 0x20, 0x20,  // 90 03.  
                    /* 0A20 */  0x33, 0x39, 0x20, 0x39, 0x31, 0x20, 0x38, 0x39,  // 39 91 89
                    /* 0A28 */  0x20, 0x32, 0x38, 0x20, 0x30, 0x30, 0x20, 0x31,  //  28 00 1
                    /* 0A30 */  0x34, 0x20, 0x43, 0x32, 0x20, 0x30, 0x30, 0x20,  // 4 C2 00 
                    /* 0A38 */  0x30, 0x32, 0x20, 0x39, 0x31, 0x20, 0x30, 0x32,  // 02 91 02
                    /* 0A40 */  0x20, 0x34, 0x37, 0x20, 0x30, 0x30, 0x20, 0x30,  //  47 00 0
                    /* 0A48 */  0x42, 0x20, 0x30, 0x35, 0x20, 0x30, 0x45, 0x20,  // B 05 0E 
                    /* 0A50 */  0x30, 0x33, 0x20, 0x36, 0x38, 0x0A, 0x20, 0x20,  // 03 68.  
                    /* 0A58 */  0x33, 0x39, 0x20, 0x39, 0x32, 0x20, 0x31, 0x30,  // 39 92 10
                    /* 0A60 */  0x20, 0x45, 0x30, 0x0A, 0x20, 0x20, 0x33, 0x39,  //  E0.  39
                    /* 0A68 */  0x20, 0x42, 0x32, 0x20, 0x39, 0x31, 0x0A, 0x20,  //  B2 91. 
                    /* 0A70 */  0x20, 0x33, 0x39, 0x20, 0x42, 0x33, 0x20, 0x30,  //  39 B3 0
                    /* 0A78 */  0x31, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x42,  // 1.  39 B
                    /* 0A80 */  0x42, 0x20, 0x31, 0x33, 0x0A, 0x20, 0x20, 0x33,  // B 13.  3
                    /* 0A88 */  0x39, 0x20, 0x33, 0x42, 0x20, 0x30, 0x33, 0x20,  // 9 3B 03 
                    /* 0A90 */  0x30, 0x34, 0x20, 0x31, 0x45, 0x20, 0x30, 0x34,  // 04 1E 04
                    /* 0A98 */  0x20, 0x30, 0x34, 0x20, 0x30, 0x31, 0x0A, 0x20,  //  04 01. 
                    /* 0AA0 */  0x20, 0x30, 0x35, 0x20, 0x31, 0x31, 0x0A, 0x20,  //  05 11. 
                    /* 0AA8 */  0x20, 0x46, 0x46, 0x20, 0x37, 0x38, 0x0A, 0x20,  //  FF 78. 
                    /* 0AB0 */  0x20, 0x30, 0x35, 0x20, 0x32, 0x39, 0x0A, 0x20,  //  05 29. 
                    /* 0AB8 */  0x20, 0x46, 0x46, 0x20, 0x32, 0x38, 0x0A, 0x20,  //  FF 28. 
                    /* 0AC0 */  0x20, 0x33, 0x39, 0x20, 0x46, 0x46, 0x20, 0x31,  //  39 FF 1
                    /* 0AC8 */  0x30, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20, 0x46,  // 0.  39 F
                    /* 0AD0 */  0x42, 0x20, 0x30, 0x31, 0x0A, 0x20, 0x20, 0x33,  // B 01.  3
                    /* 0AD8 */  0x39, 0x20, 0x46, 0x30, 0x20, 0x35, 0x35, 0x0A,  // 9 F0 55.
                    /* 0AE0 */  0x20, 0x20, 0x33, 0x39, 0x20, 0x46, 0x31, 0x20,  //   39 F1 
                    /* 0AE8 */  0x41, 0x41, 0x0A, 0x20, 0x20, 0x33, 0x39, 0x20,  // AA.  39 
                    /* 0AF0 */  0x46, 0x32, 0x20, 0x36, 0x36, 0x0A, 0x3C, 0x2F,  // F2 66.</
                    /* 0AF8 */  0x44, 0x53, 0x49, 0x49, 0x6E, 0x69, 0x74, 0x53,  // DSIInitS
                    /* 0B00 */  0x65, 0x71, 0x75, 0x65, 0x6E, 0x63, 0x65, 0x3E,  // equence>
                    /* 0B08 */  0x0A, 0x3C, 0x44, 0x53, 0x49, 0x54, 0x65, 0x72,  // .<DSITer
                    /* 0B10 */  0x6D, 0x53, 0x65, 0x71, 0x75, 0x65, 0x6E, 0x63,  // mSequenc
                    /* 0B18 */  0x65, 0x3E, 0x0A, 0x20, 0x20, 0x30, 0x35, 0x20,  // e>.  05 
                    /* 0B20 */  0x32, 0x38, 0x0A, 0x20, 0x20, 0x46, 0x46, 0x20,  // 28.  FF 
                    /* 0B28 */  0x31, 0x34, 0x0A, 0x20, 0x20, 0x30, 0x35, 0x20,  // 14.  05 
                    /* 0B30 */  0x31, 0x30, 0x0A, 0x20, 0x20, 0x46, 0x46, 0x20,  // 10.  FF 
                    /* 0B38 */  0x35, 0x30, 0x0A, 0x3C, 0x2F, 0x44, 0x53, 0x49,  // 50.</DSI
                    /* 0B40 */  0x54, 0x65, 0x72, 0x6D, 0x53, 0x65, 0x71, 0x75,  // TermSequ
                    /* 0B48 */  0x65, 0x6E, 0x63, 0x65, 0x3E, 0x0A, 0x3C, 0x47,  // ence>.<G
                    /* 0B50 */  0x72, 0x6F, 0x75, 0x70, 0x20, 0x69, 0x64, 0x3D,  // roup id=
                    /* 0B58 */  0x27, 0x42, 0x61, 0x63, 0x6B, 0x6C, 0x69, 0x67,  // 'Backlig
                    /* 0B60 */  0x68, 0x74, 0x20, 0x43, 0x6F, 0x6E, 0x66, 0x69,  // ht Confi
                    /* 0B68 */  0x67, 0x75, 0x72, 0x61, 0x74, 0x69, 0x6F, 0x6E,  // guration
                    /* 0B70 */  0x27, 0x3E, 0x0A, 0x20, 0x3C, 0x42, 0x61, 0x63,  // '>. <Bac
                    /* 0B78 */  0x6B, 0x6C, 0x69, 0x67, 0x68, 0x74, 0x54, 0x79,  // klightTy
                    /* 0B80 */  0x70, 0x65, 0x3E, 0x32, 0x3C, 0x2F, 0x42, 0x61,  // pe>2</Ba
                    /* 0B88 */  0x63, 0x6B, 0x6C, 0x69, 0x67, 0x68, 0x74, 0x54,  // cklightT
                    /* 0B90 */  0x79, 0x70, 0x65, 0x3E, 0x0A, 0x20, 0x3C, 0x42,  // ype>. <B
                    /* 0B98 */  0x61, 0x63, 0x6B, 0x6C, 0x69, 0x67, 0x68, 0x74,  // acklight
                    /* 0BA0 */  0x50, 0x6D, 0x69, 0x63, 0x43, 0x6F, 0x6E, 0x74,  // PmicCont
                    /* 0BA8 */  0x72, 0x6F, 0x6C, 0x54, 0x79, 0x70, 0x65, 0x3E,  // rolType>
                    /* 0BB0 */  0x33, 0x3C, 0x2F, 0x42, 0x61, 0x63, 0x6B, 0x6C,  // 3</Backl
                    /* 0BB8 */  0x69, 0x67, 0x68, 0x74, 0x50, 0x6D, 0x69, 0x63,  // ightPmic
                    /* 0BC0 */  0x43, 0x6F, 0x6E, 0x74, 0x72, 0x6F, 0x6C, 0x54,  // ControlT
                    /* 0BC8 */  0x79, 0x70, 0x65, 0x3E, 0x0A, 0x20, 0x3C, 0x44,  // ype>. <D
                    /* 0BD0 */  0x69, 0x73, 0x70, 0x6C, 0x61, 0x79, 0x52, 0x65,  // isplayRe
                    /* 0BD8 */  0x73, 0x65, 0x74, 0x49, 0x6E, 0x66, 0x6F, 0x3E,  // setInfo>
                    /* 0BE0 */  0x30, 0x20, 0x35, 0x30, 0x30, 0x30, 0x20, 0x31,  // 0 5000 1
                    /* 0BE8 */  0x30, 0x30, 0x30, 0x20, 0x31, 0x30, 0x30, 0x30,  // 000 1000
                    /* 0BF0 */  0x30, 0x20, 0x30, 0x3C, 0x2F, 0x44, 0x69, 0x73,  // 0 0</Dis
                    /* 0BF8 */  0x70, 0x6C, 0x61, 0x79, 0x52, 0x65, 0x73, 0x65,  // playRese
                    /* 0C00 */  0x74, 0x49, 0x6E, 0x66, 0x6F, 0x3E, 0x0A, 0x3C,  // tInfo>.<
                    /* 0C08 */  0x2F, 0x47, 0x72, 0x6F, 0x75, 0x70, 0x3E, 0x0A,  // /Group>.
                    /* 0C10 */  0x00                                             // .
                })
                Local0 = PCFG /* \_SB_.GPU0._ROM.PCFG */
                If ((Arg1 > 0x1000))
                {
                    Local1 = 0x1000
                }
                Else
                {
                    Local1 = Arg1
                }

                Return (Mid (Local0, Arg0, Local1))
            }

            Method (PROT, 0, NotSerialized)
            {
                Return (0x5A)
            }
        }

        Scope (IC10)
        {
            Device (BL00)
            {
                Name (_HID, "KNTC8866")  // _HID: Hardware ID
                Name (_UID, Zero)  // _UID: Unique ID
                Name (_DDN, "TB321FU KTZ8866 display backlight")  // _DDN: DOS Device Name
                Name (_DEP, Package (0x03)  // _DEP: Dependencies
                {
                    IC10, 
                    GIO0, 
                    CLKC
                })
                Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
                {
                    I2cSerialBusV2 (0x0011, ControllerInitiated, 0x00061A80,
                        AddressingMode7Bit, "\\_SB.IC10",
                        0x00, ResourceConsumer, , Exclusive,
                        )
                    GpioIo (Exclusive, PullNone, 0x0000, 0x00C8, IoRestrictionOutputOnly,
                        "\\_SB.GIO0", 0x00, ResourceConsumer, ,
                        )
                        {   // Pin list
                            0x0057
                        }
                })
                Method (BMAX, 0, NotSerialized)
                {
                    Return (0x07FF)
                }
            }
        }
    }

    Scope (_SB)
    {
        Device (TSEM)
        {
            Name (_HID, "QCOM8059")  // _HID: Hardware ID
            Name (_CID, EisaId ("PNP0C02") /* PNP Motherboard Resources */)  // _CID: Compatible ID
            Name (_STA, 0x0F)  // _STA: Status
            Name (_CRS, ResourceTemplate ()  // _CRS: Current Resource Settings
            {
                Memory32Fixed (ReadOnly,
                    0x0C228000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x0C229000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x0C22A000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x0C222000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x0C223000,         // Address Base
                    0x00001000,         // Address Length
                    )
                Memory32Fixed (ReadOnly,
                    0x0C224000,         // Address Base
                    0x00001000,         // Address Length
                    )
            })
            OperationRegion (SR0R, SystemMemory, 0x0C222000, 0x1000)
            Field (SR0R, DWordAcc, NoLock, Preserve)
            {
                Offset (0x04), 
                CT0L,   32
            }

            OperationRegion (SR1R, SystemMemory, 0x0C223000, 0x1000)
            Field (SR1R, DWordAcc, NoLock, Preserve)
            {
                Offset (0x04), 
                CT1L,   32
            }

            OperationRegion (SR2R, SystemMemory, 0x0C224000, 0x1000)
            Field (SR2R, DWordAcc, NoLock, Preserve)
            {
                Offset (0x04), 
                CT2L,   32
            }

            OperationRegion (TM0R, SystemMemory, 0x0C228000, 0x1000)
            Field (TM0R, DWordAcc, NoLock, Preserve)
            {
                Offset (0xA0), 
                S000,   32, 
                S001,   32, 
                S002,   32, 
                S003,   32, 
                S004,   32, 
                S005,   32, 
                S006,   32, 
                S007,   32, 
                S008,   32, 
                S009,   32, 
                S00A,   32, 
                S00B,   32, 
                S00C,   32, 
                S00D,   32, 
                S00E,   32
            }

            OperationRegion (TM1R, SystemMemory, 0x0C229000, 0x1000)
            Field (TM1R, DWordAcc, NoLock, Preserve)
            {
                Offset (0xA0), 
                S100,   32, 
                S101,   32, 
                S102,   32, 
                S103,   32, 
                S104,   32, 
                S105,   32, 
                Offset (0xD4), 
                S10D,   32
            }

            OperationRegion (TM2R, SystemMemory, 0x0C22A000, 0x1000)
            Field (TM2R, DWordAcc, NoLock, Preserve)
            {
                Offset (0xA0), 
                S200,   32
            }

            Method (TEMP, 3, NotSerialized)
            {
                If ((((Arg0 & 0x00200003) != 0x00200001) || ((Arg0 & 
                    (One << (Arg1 + 0x03))) == Zero)))
                {
                    Return (0xFFFFFFFF)
                }

                Local0 = Timer
                Local1 = DerefOf (Arg2)
                While (((Local1 & 0x00200000) == Zero))
                {
                    If (((Timer - Local0) >= 0x00030D40))
                    {
                        Return (0xFFFFFFFF)
                    }

                    Sleep (One)
                    Local1 = DerefOf (Arg2)
                }

                Local1 &= 0x0FFF
                If ((Local1 & 0x0800))
                {
                    Return (((Local1 + 0x0AAC) - 0x1000))
                }

                Return ((Local1 + 0x0AAC))
            }
        }
    }

    Scope (_TZ)
    {
        ThermalZone (C000)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, One, RefOf (\_SB.TSEM.S001)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C001)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x02, RefOf (\_SB.TSEM.S002)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C002)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x03, RefOf (\_SB.TSEM.S003)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C003)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x04, RefOf (\_SB.TSEM.S004)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C004)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x05, RefOf (\_SB.TSEM.S005)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU2
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C005)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x06, RefOf (\_SB.TSEM.S006)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU2
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C006)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x07, RefOf (\_SB.TSEM.S007)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU3
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C007)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x08, RefOf (\_SB.TSEM.S008)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU3
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C008)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x09, RefOf (\_SB.TSEM.S009)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU4
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C009)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x0A, RefOf (\_SB.TSEM.S00A)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU4
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00A)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x0B, RefOf (\_SB.TSEM.S00B)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU5
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00B)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x0C, RefOf (\_SB.TSEM.S00C)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU5
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00C)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x0D, RefOf (\_SB.TSEM.S00D)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU6
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00D)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, 0x0E, RefOf (\_SB.TSEM.S00E)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU6
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00E)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, One, RefOf (\_SB.TSEM.S101)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU7
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C00F)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, 0x02, RefOf (\_SB.TSEM.S102)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU7
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C010)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, 0x03, RefOf (\_SB.TSEM.S103)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU7
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C011)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, 0x04, RefOf (\_SB.TSEM.S104)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU0
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (C012)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, 0x05, RefOf (\_SB.TSEM.S105)))
            }

            Name (_TZD, Package (0x01)  // _TZD: Thermal Zone Devices
            {
                \_SB.SYSM.CLS0.CPU1
            })
            Name (_CRT, 0x0EF8)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (AOS0)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT0L, Zero, RefOf (\_SB.TSEM.S000)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (AOS1)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, Zero, RefOf (\_SB.TSEM.S100)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (AOS2)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT2L, Zero, RefOf (\_SB.TSEM.S200)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }

        ThermalZone (DDRT)
        {
            Method (_TMP, 0, NotSerialized)  // _TMP: Temperature
            {
                Return (\_SB.TSEM.TEMP (\_SB.TSEM.CT1L, 0x0D, RefOf (\_SB.TSEM.S10D)))
            }

            Name (_CRT, 0x0F2A)  // _CRT: Critical Temperature
            Name (_TZP, 0x0A)  // _TZP: Thermal Zone Polling
        }
    }
}

