#!/usr/bin/env python3
"""Generate nvt_fw_blob.h for caihongtouch.c from caihong's FW_NT36532_HUAXING.img.

Input is the Oplus firmware container (/odm/firmware/tp/23926/FW_NT36532_HUAXING.img,
250064 B): a 0x50-byte "FwUp" header followed by the raw Novatek NT36532 firmware
(250016 B, starts with 00 02 00 00 = the Novatek 'headerEnd 0x200' blob that
caihongtouch.c's NvtDownloadFirmware() parser expects — same layout as TB710's blob).
"""
import pathlib
import sys

src = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "fw/FW_NT36532_HUAXING.img")
out = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else "nvt_fw_blob.h")
d = src.read_bytes()
assert d[:4] == b"FwUp" and d[0x50:0x54] == b"\x00\x02\x00\x00", "unexpected fw container"
blob = d[0x50:]

lines = [
    "/* Auto-generated from FW_NT36532_HUAXING.img +0x50 (%d bytes) - do not edit */" % len(blob),
    "#pragma once",
    "#define NVT_FW_BLOB_SIZE %du" % len(blob),
    "static const unsigned char g_NvtFwBlob[NVT_FW_BLOB_SIZE] = {",
]
for i in range(0, len(blob), 16):
    lines.append("  " + ",".join("0x%02x" % b for b in blob[i:i + 16]) + ",")
lines.append("};")
out.write_text("\n".join(lines) + "\n", encoding="ascii")
print("wrote %s (%d bytes blob)" % (out, len(blob)))
