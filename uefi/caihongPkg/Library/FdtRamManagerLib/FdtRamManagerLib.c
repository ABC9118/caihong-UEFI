/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/*
 * Ported verbatim from conasg/pad2-os uefi/mu/caihongPkg/Library/FdtRamManagerLib/
 * (BSD-2-Clause-Patent). Open-source DRAM discovery from ABL's preserved FDT
 * (SKU/RAM-size agnostic).
 *
 * caihong-woa iter3.10：替代厂商 RamManagerLib（其 GetUsableMemoryRanges 消费
 * gEfiRamPartitionProtocolGuid——开源树无发布方，run#17 活体 ASSERT 根源）。
 * 无 Sec handoff HOB 时优雅返回 EFI_NOT_FOUND（RamManagerDxe 入口随之返回，
 * DXE 派发继续，内存图仍由 PEI MemoryMapLib HOB 提供——1C 诊断行为不变）；
 * 阶段 2 Sec 保存 ABL FDT + handoff HOB（GUID 0x639ed802-… 保持一致）后自动
 * 激活全功能 RAM 发现。
 */
#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/FdtLib.h>
#include <Library/HobLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/RamManagerLib.h>

#define MAX_RAM_RANGES 64

STATIC CONST EFI_GUID mPad2HandoffGuid = {
  0x639ed802, 0xc120, 0x4af7, {0xb1, 0xfa, 0x1a, 0x8c, 0x83, 0xdc, 0xf6, 0x52}
};

STATIC UINT64
ReadFdtCells (
  IN CONST UINT8 *Ptr,
  IN INT32        Cells
  )
{
  UINT64 Val = 0;
  for (INT32 I = 0; I < Cells; ++I) {
    UINT32 Word = ((UINT32)Ptr[I * 4 + 0] << 24) |
                  ((UINT32)Ptr[I * 4 + 1] << 16) |
                  ((UINT32)Ptr[I * 4 + 2] << 8)  |
                  ((UINT32)Ptr[I * 4 + 3]);
    Val = (Val << 32) | Word;
  }
  return Val;
}

STATIC VOID
SubtractReserved (
  IN OUT EFI_MEMORY_RANGE *Ranges,
  IN OUT UINTN            *Count,
  IN     UINT64            ResBase,
  IN     UINT64            ResLen
  )
{
  UINT64 ResEnd;
  if (ResLen == 0) {
    return;
  }
  /* Page-align reserved exclusion outward so no partial page is exposed. */
  ResEnd  = (ResBase + ResLen + EFI_PAGE_MASK) & ~(UINT64)EFI_PAGE_MASK;
  ResBase = ResBase & ~(UINT64)EFI_PAGE_MASK;
  if (ResEnd <= ResBase) {
    return;
  }

  for (UINTN I = 0; I < *Count; ) {
    UINT64 Base = Ranges[I].Address;
    UINT64 End  = Base + Ranges[I].Length;

    if (ResEnd <= Base || ResBase >= End) {
      ++I;
      continue;
    }

    if (ResBase <= Base && ResEnd >= End) {
      /* Completely covered: remove entry. */
      (*Count)--;
      for (UINTN J = I; J < *Count; ++J) {
        Ranges[J] = Ranges[J + 1];
      }
      continue;
    }

    if (ResBase <= Base) {
      /* Trim head. */
      Ranges[I].Address = ResEnd;
      Ranges[I].Length  = End - ResEnd;
      ++I;
      continue;
    }

    if (ResEnd >= End) {
      /* Trim tail. */
      Ranges[I].Length  = ResBase - Base;
      ++I;
      continue;
    }

    /* Split into two ranges. */
    Ranges[I].Length = ResBase - Base;
    if (*Count < MAX_RAM_RANGES) {
      for (UINTN J = *Count; J > I + 1; --J) {
        Ranges[J] = Ranges[J - 1];
      }
      Ranges[I + 1].Address = ResEnd;
      Ranges[I + 1].Length  = End - ResEnd;
      (*Count)++;
      I += 2;
    } else {
      ++I;
    }
  }
}

EFI_STATUS
GetUsableMemoryRanges (
  OUT EFI_MEMORY_RANGE **Range,
  OUT UINT8             *RangeCount
  )
{
  VOID             *Hob;
  UINT64            Handoff[4];
  VOID             *Fdt;
  UINT64            FdtBytes;
  INT32             AddrCells, SizeCells;
  INT32             Node, ResRoot, Sub;
  EFI_MEMORY_RANGE *Out;
  UINTN             Count = 0;

  if (Range == NULL || RangeCount == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  /* Out-param hygiene (iter3.11)：所有失败路径必须把调用方指针留 NULL。
   * 上游 RamManager.c ManageRam 的 cleanup 对未初始化局部 MemoryRange 做
   * FreePool（run#29 真机 ASSERT [DxeCore] Pool.c(730) 根源，evidence §T）；
   * pad2-os 因其 Sec 恒提供 handoff HOB 而从未走过此失败路径。 */
  *Range      = NULL;
  *RangeCount = 0;

  Hob = GetFirstGuidHob (&mPad2HandoffGuid);
  if (Hob == NULL || GET_GUID_HOB_DATA_SIZE (Hob) != sizeof (Handoff)) {
    DEBUG ((DEBUG_ERROR, "FdtRamManagerLib: missing handoff HOB\n"));
    return EFI_NOT_FOUND;
  }

  CopyMem (Handoff, GET_GUID_HOB_DATA (Hob), sizeof (Handoff));
  Fdt      = (VOID *)(UINTN)Handoff[2];
  FdtBytes = Handoff[3];
  if (Fdt == NULL || FdtBytes < 40 || FdtCheckHeader (Fdt) != 0) {
    /* iter3.53: NOT_FOUND, not COMPROMISED_DATA. caihong's ABL hands x0/x1 over as
     * non-DTB values (log: "abl x0=0xB684A000 ... saved=0x0"), so there is simply no
     * saved FDT here - that is "absent", not "corrupted". Out params are already
     * NULL/0 above, so the upstream ManageRam cleanup stays safe either way; this
     * only stops the boot log from reporting a false data-integrity failure. */
    DEBUG ((DEBUG_ERROR, "FdtRamManagerLib: no saved FDT in handoff (x0 was not a DTB)\n"));
    return EFI_NOT_FOUND;
  }

  AddrCells = FdtAddressCells (Fdt, 0);
  SizeCells = FdtSizeCells (Fdt, 0);
  if (AddrCells < 1 || AddrCells > 2 || SizeCells < 1 || SizeCells > 2) {
    AddrCells = 2;
    SizeCells = 2;
  }

  Out = AllocateZeroPool (sizeof (EFI_MEMORY_RANGE) * MAX_RAM_RANGES);
  if (Out == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  /* Collect all /memory nodes (works across 8 GB / 12 GB / 16 GB Pad 2 SKUs). */
  Node = -1;
  while ((Node = FdtNodeOffsetByPropValue (Fdt, Node, "device_type", "memory", 7)) >= 0) {
    INT32        Len = 0;
    CONST UINT8 *Reg = FdtGetProp (Fdt, Node, "reg", &Len);
    INT32        Stride = (AddrCells + SizeCells) * 4;
    if (Reg == NULL || Len < Stride) {
      continue;
    }
    for (INT32 Off = 0; Off + Stride <= Len && Count < MAX_RAM_RANGES; Off += Stride) {
      UINT64 Base = ReadFdtCells (Reg + Off, AddrCells);
      UINT64 Size = ReadFdtCells (Reg + Off + AddrCells * 4, SizeCells);
      UINT64 AlignedBase = (Base + EFI_PAGE_MASK) & ~(UINT64)EFI_PAGE_MASK;
      UINT64 End         = (Base + Size) & ~(UINT64)EFI_PAGE_MASK;
      if (End > AlignedBase) {
        Out[Count].Address = AlignedBase;
        Out[Count].Length  = End - AlignedBase;
        Count++;
      }
    }
  }

  if (Count == 0) {
    FreePool (Out);
    DEBUG ((DEBUG_ERROR, "FdtRamManagerLib: no /memory ranges in saved FDT\n"));
    return EFI_NOT_FOUND;
  }

  /* Exclude any FDT /memreserve/ entries. */
  INTN RsvNum = FdtGetNumberOfReserveMapEntries (Fdt);
  for (INTN I = 0; I < RsvNum; ++I) {
    UINT64 RsvAddr = 0;
    UINT64 RsvSize = 0;
    if (FdtGetReserveMapEntry (Fdt, I, &RsvAddr, &RsvSize) == 0 && RsvSize > 0) {
      SubtractReserved (Out, &Count, RsvAddr, RsvSize);
    }
  }

  /* Exclude any fixed no-map /reserved-memory subnodes from ABL's FDT. */
  ResRoot = FdtPathOffset (Fdt, "/reserved-memory");
  if (ResRoot >= 0) {
    INT32 RAddr = FdtAddressCells (Fdt, ResRoot);
    INT32 RSize = FdtSizeCells (Fdt, ResRoot);
    if (RAddr < 1 || RAddr > 2 || RSize < 1 || RSize > 2) {
      RAddr = AddrCells;
      RSize = SizeCells;
    }
    INT32 RStride = (RAddr + RSize) * 4;
    for (Sub = FdtFirstSubnode (Fdt, ResRoot); Sub >= 0; Sub = FdtNextSubnode (Fdt, Sub)) {
      INT32        NoMapLen = 0, RegLen = 0;
      CONST UINT8 *Reg;
      if (FdtGetProp (Fdt, Sub, "no-map", &NoMapLen) == NULL) {
        continue;
      }
      Reg = FdtGetProp (Fdt, Sub, "reg", &RegLen);
      if (Reg == NULL || RegLen < RStride) {
        continue;
      }
      for (INT32 Off = 0; Off + RStride <= RegLen; Off += RStride) {
        UINT64 Base = ReadFdtCells (Reg + Off, RAddr);
        UINT64 Size = ReadFdtCells (Reg + Off + RAddr * 4, RSize);
        SubtractReserved (Out, &Count, Base, Size);
      }
    }
  }

  *Range      = Out;
  *RangeCount = (UINT8)Count;
  return EFI_SUCCESS;
}
