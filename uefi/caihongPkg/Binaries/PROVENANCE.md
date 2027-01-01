# Stock PIL binaries (`A` route)

User decision: use the device's own Qualcomm PIL implementation to bring
ADSP up before Windows, so the PMIC GLINK transport can answer and the USB
VBUS/OTG path can be tested.

Source image (not committed): `stock_pl2.bin`, SHA-256
`6c9babd73337d676bdcdca8a37a5d365a6a35574c7578160cbfb7823be744158`.

| File | Source offset | Length | SHA-256 |
|---|---:|---:|---|
| `QcomPkg/Drivers/PILDxe/PILDxe.efi` | `0x2BD714` | `0x1F000` | `83568450BCBFF89FA7A331F8A426F22BBD88F2C61C40C529A6DB6222F9EB4E77` |
| `QcomPkg/Drivers/PILProxyDxe/PILProxyDxe.efi` | `0x2DC74C` | `0xA000` | `81BBF5C33A3CB69BDE4FAE40B7C80FC5068EDE25AB49CF36FC6A50A8F9E208B3` |
| `RawFiles/uefipil.cfg` | `0x3979B0` | `0x1C76` | `A1303D4FF289EE8CBBC57A4F71E954EA670BB67826FEEA23C9C32FB9A0BAFD52` |

FFS file identities recovered with UEFIExtract from the source image:

- `PILDxe`: `1D317734-4083-47C6-83EA-E3A42F2A6BFF`
- `PILProxyDxe`: `8CF9C920-D5E6-4DAC-BEF9-6E6A4EEC7ADD`
- `uefipil.cfg`: `21E9BDD9-6C3F-4F10-84A5-BBEC322741F1`

The files are unmodified bytes from the device's stock firmware. They are
included for this device-specific experimental firmware only; this does not
replace or change the project's code license. Stock binary distribution does
not grant redistribution rights outside this private firmware workflow.

`CaiHongAdspPilDxe` is the only new board-side code. It selects the active
`modem_a/b` GPT partition, checks `\image\adsp_dtb.mdt` and
`\image\adsp.mdt`, exposes an `EFI_PARTITION_ENTRY` under Qualcomm's private
`FE2555BE-D716-4686-B9D0-79DB5921B70D` GUID, temporarily hides other basic-data
partition type protocols, calls `ProcessPilImageExt(L"FULL_ADSP")`, and restores
everything. It never writes the GPT or the firmware partitions.
