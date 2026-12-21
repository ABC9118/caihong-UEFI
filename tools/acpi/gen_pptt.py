#!/usr/bin/env python3
"""Generate PPTT.aml for caihong (OnePlus Pad Pro OPD2513 / SM8650).

Topology measured on the device (evidence/15-cpu-topology.txt, cpufreq):
8 CPUs, all physical_package_id=0, core_id restarts per cluster, and the
max-frequency groups match those clusters:

  cpu0,1     2265.6 MHz  (A520)     core_id 0,1
  cpu2,3,4   3148.8 MHz  (A720m)    core_id 0,1,2
  cpu5,6     2956.8 MHz  (A720)     core_id 0,1
  cpu7       3302.4 MHz  (X4)       core_id 0

ACPI processor UIDs come from our own MADT (8 GICC subtables, uid 0..7 == cpuN),
so PPTT references are consistent with MADT by construction.

Deliberately NO Type 1 (cache) nodes: /sys/.../cpuN/cache was never dumped on this
device, and PPTT cache size/line/level values must be measured, not copied from
another SM8650 board. Add them once that evidence exists (ACPI 6.3 5.2.29.2).

Layout (ACPI 6.3 5.2.29.1 Processor Hierarchy Node, Type 0), little endian:
  u8 Type=0 | u8 Flags | u16 Length | u32 Reserved | u32 PrivateResources[]
  u32 Parent | u32 AcpiProcessorId   (last field only when Flags bit1 is set)
  => Length = 12 + 4*len(PrivateResources) + (4 if Flags bit1 else 0)
Flags: bit0 node is a physical package, bit1 ACPI processor ID valid,
       bit2 node is a thread, bit3 leaf node (rev >= 2).
Parent = byte offset of the parent node from the table start; 0 for the root.
"""
import struct
import sys

OEM_ID = b"QCOMEDK2"[:6]
CREATOR_ID = b"CAIH"
CREATOR_REV = 1
HDR = 36

# name, cpus (== MADT GICC uids)
CLUSTERS = [
    ("A520", [0, 1]),
    ("A720m", [2, 3, 4]),
    ("A720", [5, 6]),
    ("X4", [7]),
]

def u32(v):
    return struct.pack("<I", v)

def proc_node(flags, length, parent, proc_id=None, private=()):
    b = bytearray()
    b += bytes([0, flags, length & 0xFF, (length >> 8) & 0xFF])
    b += u32(0)                                  # Reserved
    for rid in private:
        b += u32(rid)
    b += u32(parent)
    if flags & 0x02:
        b += u32(proc_id)
    assert len(b) == length, (flags, len(b), length)
    return b

body = bytearray()

# 1) root: physical package, Flags bit0, no resources, parent 0 -> 12 bytes
pkg_off = HDR + len(body)
body += proc_node(0x01, 12, 0)

# 2) one node per cluster: not a package, no processor id -> 12 bytes
cluster_off = []
for name, cpus in CLUSTERS:
    cluster_off.append((HDR + len(body), cpus))
    body += proc_node(0x00, 12, pkg_off)

# 3) one leaf per CPU: processor id valid + leaf -> 16 bytes
nleaf = 0
for off, cpus in cluster_off:
    for uid in cpus:
        body += proc_node(0x02 | 0x08, 16, off, uid)
        nleaf += 1

table = bytearray()
table += b"PPTT"
table += u32(HDR + len(body))
table += bytes([2])                     # Revision 2 (ACPI 6.3: leaf/thread flags)
cksum_at = len(table)
table += b"\x00"
table += OEM_ID
table += b"CAIHPPTT"
table += u32(CREATOR_REV)
table += CREATOR_ID
table += u32(CREATOR_REV)
assert len(table) == HDR, len(table)
table += body
s = sum(table) & 0xFF
table[cksum_at] = (256 - s) & 0xFF
assert sum(table) & 0xFF == 0
assert struct.unpack_from("<I", table, 4)[0] == len(table)

out = sys.argv[1] if len(sys.argv) > 1 else "PPTT.aml"
with open(out, "wb") as fh:
    fh.write(bytes(table))
print("PPTT: %d bytes, 1 package + %d clusters + %d processors, checksum ok" % (len(table), len(CLUSTERS), nleaf))
