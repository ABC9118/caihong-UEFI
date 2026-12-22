#!/usr/bin/env python3
r"""Generate IORT.aml for caihong (OnePlus Pad Pro / SM8650 / qsmmu-500).

iter3.81 rewrite: the previous generator (iter3.64..3.69) wrote a table whose
layout did NOT match the ACPI spec:
  * node header was six UINT32s (24 bytes) instead of
    u8 Type + u16 Length + u8 Revision + u32 Identifier + u32 MappingCount
    + u32 MappingOffset (= 16 bytes, ACPI_IORT_NODE in acpica actbl2.h);
  * the SMMU node used Type 4 (ACPI_IORT_NODE_SMMU_V3) with an SMMUv1/v2 body;
    Type 3 is ACPI_IORT_NODE_SMMU (v1/v2), 4 is SMMUv3;
  * the named-component body was (u64 node_ref + u32 event_stream + ...) - not
    the spec's (u32 NodeFlags, u64 MemoryProperties, u8 MemoryAddressLimit,
    DeviceName[]);
  * the ID mapping entry was 24 bytes (6 x u32) instead of 20 bytes (5 x u32).
So #115/#116/#117/#118 were malformed-table tests; the "IORT kills boot"
verdict is withdrawn and the IORT route is re-opened (reference: the working
OnePlus Pad 2 Pro / erhai WoA firmware publishes IORT built from its XBL DT
via IortDtDxe; the Qualcomm EDK2 IORT dump in tools/acpi/ref-IORT.aml decodes
cleanly with the same structures).

Layout (ACPI 6.0 IORT rev 0, little endian):
  table header(36):
    'IORT', u32 length, u8 rev=0, u8 checksum, oem_id[6], oem_table_id[8],
    u32 oem_rev, creator_id[4], u32 creator_rev
  u32 NodeCount, u32 NodeOffset(=48), u32 Reserved
  node header(16): u8 Type, u16 Length, u8 Rev=0, u32 Identifier,
                   u32 MappingCount, u32 MappingOffset
  node data follows immediately (packed, no alignment):
    Type 3 (SMMU v1/v2) body (52 bytes):
      u64 BaseAddress, u64 Span, u32 Model, u32 Flags,
      u32 GlobalInterruptOffset, u32 ContextInterruptCount,
      u32 ContextInterruptOffset, u32 PmuInterruptCount,
      u32 PmuInterruptOffset
    Type 1 (Named Component) body:
      u32 NodeFlags, u64 MemoryProperties, u8 MemoryAddressLimit,
      char DeviceName[]   (NUL-terminated namespace path)
    ID mapping entry (20 bytes):
      u32 InputBase, u32 IdCount, u32 OutputBase, u32 OutputReference,
      u32 Flags
"""
import struct
import sys

OEM_ID = b"CAIHG "
OEM_TABLE_ID = b"CAIHIORT"
CREATOR_ID = b"CAIH"
CREATOR_REV = 1
TABLE_HDR = 36
NODE_HDR = 16

SMMU_BASE = 0x15000000          # DT /soc/apps-smmu@15000000
SMMU_SPAN = 0x100000            # DT reg <0x15000000 0x100000>
SMMU_MODEL = 3                  # ACPI_IORT_SMMU_CORELINK_MMU500 (DT qsmmu-v500)
UFS_SID = 0x60                  # DT ufshc@1d84000 iommus = <0x52 0x60 0>
UFS_PATH = b"\\_SB.UFS0"        # DSDT UFS0 (QCOM24A5)
MEM_PROPS_COHERENT = 0x0100000000000001  # CC=1 (coherent), MF=COHERENCY
MEM_ADDR_LIMIT = 40             # 2^40 window (as QCOM's ref UFS0 node)


def u16(v):
    return struct.pack("<H", v)


def u32(v):
    return struct.pack("<I", v)


def node_header(n_type, length, identifier=0, map_count=0, map_offset=0):
    return struct.pack("<BHBIII", n_type, length, 0, identifier,
                       map_count, map_offset)


# --- node 0: SMMU (v1/v2), apps_smmu, no ITS interrupts (UFS IRQ is a wired SPI)
smmu_off = TABLE_HDR + 12   # 48: NodeCount(4) + NodeOffset(4) + Reserved(4)
smmu_body = struct.pack("<QQIIIIIII", SMMU_BASE, SMMU_SPAN, SMMU_MODEL, 0,
                        0, 0, 0, 0, 0)
assert len(smmu_body) == 44
smmu_node = node_header(3, NODE_HDR + len(smmu_body)) + smmu_body
assert len(smmu_node) == 60

# --- node 1: named component \_SB.UFS0 with one ID mapping -> SMMU node
name = UFS_PATH + b"\x00"
named_body = struct.pack("<IQB", 0, MEM_PROPS_COHERENT, MEM_ADDR_LIMIT) + name
assert len(named_body) == 13 + len(name)
mapping = struct.pack("<IIIII", UFS_SID, 1, 0, smmu_off, 0)
assert len(mapping) == 20
map_off = NODE_HDR + len(named_body)
named_node = (node_header(1, NODE_HDR + len(named_body) + len(mapping),
                          identifier=0, map_count=1, map_offset=map_off)
              + named_body + mapping)

body = smmu_node + named_node
total = TABLE_HDR + 12 + len(body)
table = bytearray()
table += b"IORT"
table += u32(total)
table += bytes([0])            # revision 0 (ACPI 6.0)
cksum_at = len(table)
table += b"\x00"
table += OEM_ID + OEM_TABLE_ID + u32(1) + CREATOR_ID + u32(CREATOR_REV)
assert len(table) == TABLE_HDR
table += u32(2)                # NodeCount
table += u32(TABLE_HDR + 12)   # NodeOffset = 48
table += u32(0)                # Reserved
table += body
assert len(table) == total
table[cksum_at] = (256 - (sum(table) & 0xFF)) & 0xFF
assert sum(table) & 0xFF == 0

# --- self check: re-parse the bytes we just built with the spec structure
assert table[:4] == b"IORT"
assert struct.unpack_from("<I", table, 4)[0] == len(table)
n_cnt, n_off = struct.unpack_from("<II", table, 36)
assert (n_cnt, n_off) == (2, 48)
t0, l0, r0, id0, mc0, mo0 = struct.unpack_from("<BHBIII", table, 48)
assert (t0, l0, r0, mc0, mo0) == (3, 60, 0, 0, 0)
base, span, model = struct.unpack_from("<QQI", table, 48 + NODE_HDR)
assert (base, span, model) == (SMMU_BASE, SMMU_SPAN, SMMU_MODEL)
n1 = 48 + 60
t1, l1, r1, id1, mc1, mo1 = struct.unpack_from("<BHBIII", table, n1)
assert (t1, r1, id1, mc1) == (1, 0, 0, 1)
nf, mp, mal = struct.unpack_from("<IQB", table, n1 + NODE_HDR)
assert (nf, mp, mal) == (0, MEM_PROPS_COHERENT, MEM_ADDR_LIMIT)
nm = table[n1 + NODE_HDR + 13:n1 + NODE_HDR + 13 + len(name)]
assert nm == name
ib, ic, ob, orf, fl = struct.unpack_from("<IIIII", table, n1 + mo1)
assert (ib, ic, ob, orf, fl) == (UFS_SID, 1, 0, smmu_off, 0)
assert orf == 48 and table[orf:orf + 4] == b"\x03\x3c\x00\x00"

out = sys.argv[1] if len(sys.argv) > 1 else "IORT.aml"
with open(out, "wb") as fh:
    fh.write(bytes(table))
print("IORT: %d bytes; SMMU(type3,MMU-500)@%x span %x; named %s SID 0x%x -> node@%d"
      % (len(table), SMMU_BASE, SMMU_SPAN, UFS_PATH.decode(), UFS_SID, smmu_off))
