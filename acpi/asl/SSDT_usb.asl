// SSDT_usb.asl — USB host controller ACPI description
//
// Promoted 2027-01-01 after the Stage 5 DWC3 host-role write was verified on
// device (PROJECT-STATE #197: GCTL PRTCAPDIR=1, QSCRATCH HS_PHY_CTRL cleared,
// PE stable). Wired via AcpiTables.inf [Binaries] ASL|SSDT_usb.aml and the
// build.sh iasl loop, so the table is embedded in the FD.
// Boundary unchanged: this table only publishes the controller (PNP0D10).
// Type-C 5V boost (PMIC GLINK) and role-switch/ACPI UCSI are separate layers.
//
// Contract basis:
//   - shawude/oneplus13-sm8750-woa SM8750 recipe (same IP family): PNP0D10 +
//     Memory 0x0A600000/0x100000 + GSIV 0xA5 + _CCA=0; Windows inbox USBXHCI
//     binds PNP0D10 and takes the first Memory descriptor as base
//     (input-device-analysis.md section 3.3).
//   - oneplus-open-windows drivers/usb/OpenUsbHost same contract
//     (lenovo-tb710fu-package-analysis.md L47/L171).
//   - Local DT ground truth (USB-GROUNDTRUTH-2026-12-28 section 1): ssusb
//     reg core_base=0x0A600000/0x100000; dwc3 interrupts=<0 0x85 4> = GSIV 165;
//     dr_mode=otg.
//
// Draft boundaries (declared honestly):
//   - QSCRATCH 0x0A6F8800 is consumed internally by kernel dwc3-msm driver,
//     not described in _CRS (same as shawude form).
//   - tcsr_dyn_en_dis 0x01FC6000 = CLK_TCSR region (already mapped by
//     MemoryMapLib); ACPI description form TBD.
//   - eUSB2 repeater@fd00 (SPMI pm8550b@7) = tb710batt 0x7FD forbidden zone:
//     any driver writing PMIC charger registers must not touch it (Lenovo
//     patch-1 discipline); official param-override-seq(-host) recipes already
//     committed in acpi/resource-map.csv L7291/L7292.
//   - UCSI/altmode/PD/VBUS go through pmic_glink -> ADSP (live modules
//     ucsi-glink/altmode-glink/charger_ulog_glink); Windows inbox UCSI binding
//     form to be verified after U2 - this draft does NOT describe a UCSI node.
//   - usb-role-switch DT graph endpoint peer (phandle 0x582) not located -
//     role-switch ACPI description pending (USB-GROUNDTRUTH section 5-6).
//   - sec USB controller (gdsc@1a5004/@1a600c) unused on this device - not
//     described.

DefinitionBlock ("", "SSDT", 2, "CAIHG", "USB0CAND", 0x00000001)
{
  Device (USB0)
  {
    Name (_HID, "PNP0D10")  // USB host controller (inbox USBXHCI bind entry)
    Name (_UID, One)
    Name (_CCA, Zero)       // non-cache-coherent (qcom platform convention; same discipline as pipa Wi-Fi _CCA=0)
    Name (_CRS, ResourceTemplate ()
    {
      Memory32Fixed (ReadWrite, 0x0A600000, 0x100000, )  // dwc3 core (DT reg core_base)
      Interrupt (ResourceConsumer, Level, ActiveHigh, Shared, ,, ) { 165 }  // GSIV 0xA5 (DT hwirq 133 + 32)
    })
    // Note: _STA/power roles are deferred to the U2 sequence and the
    // role-switch line (later batch); this draft = minimal enumeration set.
  }
}
