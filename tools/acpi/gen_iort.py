#!/usr/bin/env python3
r"""Generate IORT.aml for caihong (OnePlus Pad Pro / SM8650 / qsmmu-500).

Purpose: Windows ARM64 (HAL + storage stack) consumes IORT to program the
apps_smmu for named-component devices. Without IORT the inbox storufs driver
issues raw physical DMA; the platform's UFS DMA window is <4GB (Android DT
qcom,iommu-dma-addr-pool = 0x1000/0xfffff000 proves the device never DMAes
above 4GB), while caihong's 16GB RAM is 2-4GB + 34-48GB, so most buffers are
unreachable -> doorbell never completes -> boot hang at spinner (PE + full
Windows, #108..#114 evidence chain).

Nodes (minimal, UFS only — single variable):
  1) SMMUv1/2 node (type 4): apps_smmu @0x15000000 (DT /soc/apps-smmu@15000000,
     compatible qcom,qsmmu-v500 => ARM MMU-500, IORT model 0 = generic,
     driver discovers via IIDR). No ITS (UFS IRQ is wired SPI 265/GSI 297).
  2) Named component node (type 1) "\_SB.UFS0" (DSDT QCOM24A5 device) with
     one ID mapping: SID 0x60 -> SMMU node (DT ufshc@1d84000 iommus=<82 0x60 0>,
     live FDT, closed in iort-candidate-fields.csv).

Layout per ACPI 6.0 IORT revision 0, little endian:
  HDR(36) | u32 node_count | u32 offsets[n] | nodes...
  node header(24): u32 type, u32 revision, u32 length, u32 reserved,
                   u32 id_mapping_count, u32 id_mapping_offset (node-relative)
  SMMU body(24):   u64 base, u32 its_handle, u32 model, u32 flags, u32 reserved
  NAMED body(28):  u64 node_reference(0=ACPI path), u32 event_stream_id(0xFFFFFFFF none),
                   u16 padding, u8 reserved, u8 flags, u32 reserved1, u64 reserved2
                   + NULL-terminated object_name padded to 4-byte multiple
  id mapping(24):  u32 input_base, u32 id_count, u32 output_base,
                   u32 output_reference (table offset of producer node),
                   u32 flags, u32 reserved
"""
import struct
import sys

OEM_ID = b"CAIHG "
OEM_TABLE_ID = b"CAIHIORT"
CREATOR_ID = b"CAIH"
CREATOR_REV = 1
HDR = 36

SMMU_BASE = 0x15000000
UFS_SID = 0x60
UFS_PATH = b"\\_SB.UFS0"


def u32(v):
    return struct.pack("<I", v)


def node_header(n_type, length, map_count, map_offset):
    return (u32(n_type) + u32(0) + u32(length) + u32(0)
            + u32(map_count) + u32(map_offset))


def pad4(b):
    return b + b"\x00" * ((-len(b)) % 4)


body = bytearray()

# node 0: SMMUv1/v2, no mappings, at offset 40 + 2*4 = 48
smmu_off = HDR + 4 + 2 * 4
smmu_body = (struct.pack("<Q", SMMU_BASE) + u32(0)  # its_handle: 0 = no ITS
             + u32(2)      # model: 2 = ARM MMU-500 (qcom,qsmmu-v500; iter3.65 —
                           #   model 0/generic made the Windows HAL misprogram the
                           #   stream table on #115: hang moved EARLIER than #114)
             + u32(0)      # flags
             + u32(0))
smmu_node = node_header(4, 24 + len(smmu_body), 0, 0) + smmu_body
assert len(smmu_node) == 48
body += smmu_node

# node 1: named component \_SB.UFS0 with one ID mapping -> SMMU node
name = pad4(UFS_PATH + b"\x00")
named_body = (struct.pack("<Q", 0)          # node_reference: 0 = ACPI name path
              + u32(0xFFFFFFFF)             # event_stream_id: none
              + struct.pack("<HBB", 0, 0, 0)  # padding, reserved, named_node_flags
              + u32(0)                      # reserved1
              + struct.pack("<Q", 0)        # reserved2
              + name)
mapping = (u32(UFS_SID)      # input_base = stream id
           + u32(1)          # id_count
           + u32(0)          # output_base (ignored for SMMU)
           + u32(smmu_off)   # output_reference -> SMMU node table offset
           + u32(0)          # flags
           + u32(0))         # reserved
map_offset = 24 + len(named_body)
named_node = node_header(1, 24 + len(named_body) + len(mapping), 1, map_offset) \
    + named_body + mapping
assert len(mapping) == 24
body += named_node

table = bytearray()
table += b"IORT"
table += u32(HDR + 4 + 2 * 4 + len(body))
table += bytes([0])                     # revision 0 (ACPI 6.0)
cksum_at = len(table)
table += b"\x00"
table += OEM_ID
table += OEM_TABLE_ID
table += u32(1)
table += CREATOR_ID
table += u32(CREATOR_REV)
assert len(table) == HDR
table += u32(2)                         # node_count
table += u32(smmu_off)
table += u32(HDR + 4 + 2 * 4 + len(smmu_node))
table += body
s = sum(table) & 0xFF
table[cksum_at] = (256 - s) & 0xFF
assert sum(table) & 0xFF == 0
assert struct.unpack_from("<I", table, 4)[0] == len(table)

out = sys.argv[1] if len(sys.argv) > 1 else "IORT.aml"
with open(out, "wb") as fh:
    fh.write(bytes(table))
print("IORT: %d bytes, SMMU@%x + named %s SID %x -> smmu node @%x, checksum ok"
      % (len(table), SMMU_BASE, UFS_PATH.decode(), UFS_SID, smmu_off))
