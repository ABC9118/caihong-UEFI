/**
  Copyright (c) 2011-2017, ARM Limited. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PcdLib.h>
#include <Library/DebugLib.h>
#include <Library/PrePiLib.h>
#include <Library/DebugAgentLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/SerialPortLib.h>
#include <Library/PlatformSecLib.h>
#include <Library/PrePiHobListPointerLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/TimerLib.h>
#include <Library/HobLib.h>

#include "Sec.h"

//
// 迭代 3.13（阶段 2 批 2）：ABL FDT 保存 + DXE handoff HOB。
//   ABL 于 Sec 入口经 x0 传 FDT 指针（AbleConvention；giulia 补丁
//   "publish bootloader-provided device tree" 同源，ModuleEntryPoint.S
//   捕获 x0/x1/x2）。FDT 可能落在未来 DXE 堆内——在任何内存重映射前
//   保存到 Kernel 保留区起点（0xA8000000，MemoryMapLib Reserv，容量
//   1MB），并发布 handoff HOB（GUID 与 pad2-os 一致，供 FdtRamManagerLib
//   自动激活 RAM 发现）。无合法 FDT 时全部优雅跳过（1C 行为不变）。
//
UINT64 gCaihongAblFdt   = MAX_UINT64;   // x0 at Sec entry (ABL handoff)
UINT64 gCaihongBootBase = MAX_UINT64;   // x1: boot image load base
UINT64 gCaihongBootSpan = MAX_UINT64;   // x2: measured image span

STATIC CONST EFI_GUID mCaihongHandoffGuid = {
  0x639ed802, 0xc120, 0x4af7, { 0xb1, 0xfa, 0x1a, 0x8c, 0x83, 0xdc, 0xf6, 0x52 }
};

// 迭代 3.16（run#41 裁决）：x0=0xB5840000 被魔数守卫拒绝——pad2-os 的
// x0=FDT 约定对本机 ABL 不成立。独立 HOB（项目本地 GUID，不动 pad2
// handoff 布局）携带原始寄存器值，CaiHongDiag [2b] 页转储 x0 窗口，
// 裁决 FDT 真实位置（或 ABL 根本未传 FDT）。
STATIC CONST EFI_GUID mCaihongAblRegsGuid = {
  0x4d9b7e52, 0x8a31, 0x4f6c, { 0x9d, 0x2e, 0x5b, 0xc8, 0xa4, 0x17, 0x6f, 0x39 }
};

#define CH_FDT_DEST      0xA8000000ULL   // Kernel Reserv region start
#define CH_FDT_CAPACITY  0x00100000ULL   // 1MB

STATIC UINT64 mCaihongSavedFdt = 0;
STATIC UINT64 mCaihongSavedFdtBytes = 0;

STATIC UINT32
CaiHongBe32 (
  IN CONST UINT8 *P
  )
{
  return ((UINT32)P[0] << 24) | ((UINT32)P[1] << 16) | ((UINT32)P[2] << 8) | (UINT32)P[3];
}

STATIC VOID
CaiHongPreserveAblFdt (
  VOID
  )
{
  UINT64 Source = gCaihongAblFdt;
  UINT32 Bytes;
  if (Source == MAX_UINT64 || (Source & 7U) != 0) {
    return;
  }
  if (Source >= 0xD3A00000ULL - 40) {   // FDT must stay below the DXE heap
    return;
  }
  if (CaiHongBe32 ((CONST UINT8 *)(UINTN)Source) != 0xD00DFEEDU) {
    return;
  }
  Bytes = CaiHongBe32 ((CONST UINT8 *)(UINTN)(Source + 4));
  if (Bytes < 40 || Bytes > CH_FDT_CAPACITY || Source + Bytes > 0xD3A00000ULL) {
    return;
  }
  CopyMem ((VOID *)(UINTN)CH_FDT_DEST, (CONST VOID *)(UINTN)Source, Bytes);
  WriteBackDataCacheRange ((VOID *)(UINTN)CH_FDT_DEST, Bytes);
  mCaihongSavedFdt = CH_FDT_DEST;
  mCaihongSavedFdtBytes = Bytes;
  DEBUG ((DEBUG_ERROR, "CaiHongSec: ABL FDT preserved %u bytes -> 0x%lx\n", Bytes, CH_FDT_DEST));
}

#ifndef MDEPKG_NDEBUG
STATIC
VOID
ClearFrameBuffer (VOID)
{
  EFI_MEMORY_REGION_DESCRIPTOR FrameBufferRegion;

  // Locate "Display Reserved" Memory Region
  LocateMemoryRegionByName ("Display Reserved", &FrameBufferRegion);
  LocateMemoryRegionByName ("Display_Reserved", &FrameBufferRegion);

  // Clear Memory Region
  if (FrameBufferRegion.Address != 0 && FrameBufferRegion.Length != 0) {
    ZeroMem ((VOID *)FrameBufferRegion.Address, FrameBufferRegion.Length);
  }
}

STATIC
VOID
PrintFirmwareVersion (VOID)
{
  // Clear Frame Buffer
  ClearFrameBuffer ();

  // Print UEFI Version Message
  DEBUG ((EFI_D_WARN, "\n"));
  DEBUG ((EFI_D_WARN, "Project Silicium for %a %a\n",            FixedPcdGetPtr (PcdSmbiosSystemManufacturer), FixedPcdGetPtr (PcdSmbiosSystemModel)));
  DEBUG ((EFI_D_WARN, "Firmware Version %s Build at %a on %a\n", PcdGetPtr (PcdFirmwareVersionString), __TIME__, __DATE__));
  DEBUG ((EFI_D_WARN, "\n"));
}
#endif

STATIC
EFI_STATUS
InitializeMemory (VOID)
{
  EFI_STATUS                    Status;
  EFI_MEMORY_REGION_DESCRIPTOR  UefiMemoryRegion;
  EFI_HOB_HANDOFF_INFO_TABLE   *HobList;

  // Locate "DXE Heap" Memory Region
  LocateMemoryRegionByName ("DXE Heap", &UefiMemoryRegion);
  LocateMemoryRegionByName ("DXE_Heap", &UefiMemoryRegion);

  // Save UEFI Memory Details
  UINTN UefiMemoryBase = UefiMemoryRegion.Address;
  UINTN UefiMemorySize = UefiMemoryRegion.Length;

  // Verify UEFI Memory Base
  if (UefiMemoryBase == 0 && UefiMemorySize == 0) {
    DEBUG ((EFI_D_ERROR, "Failed to Locate \"DXE Heap\" Memory Region!\n"));
    return EFI_NOT_FOUND;
  }

  // Initialize HOB List
  HobList = HobConstructor ((VOID *)UefiMemoryBase, UefiMemorySize, (VOID *)UefiMemoryBase, (VOID *)(UefiMemoryBase + UefiMemorySize));
  PrePeiSetHobList (HobList);

  // Initialize MMU & Memory HOBs
  Status = MemoryPeim (UefiMemoryBase, UefiMemorySize);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Build Stack HOB
  BuildStackHob (FixedPcdGet64 (PcdCPUCoresStackBase), FixedPcdGet32 (PcdCPUCorePrimaryStackSize));

  return EFI_SUCCESS;
}

STATIC
VOID
SecMain (VOID)
{
  EFI_STATUS Status;

#ifndef MDEPKG_NDEBUG
  // Initialize Serial Port
  Status = SerialPortInitialize ();
  if (EFI_ERROR (Status)) {
    return;
  }

  // Print Firmware Version
  PrintFirmwareVersion ();

  // 迭代 3.14（run#39 裁决）：CaiHongPreserveAblFdt 在 SecEntry 内运行、
  // 早于串口初始化——即使保存成功其日志也不可见（双重盲区）；此处无条件
  // 打印捕获原值，供下轮真机裁决 FDT 究竟在哪个寄存器（或根本未传）。
  DEBUG ((DEBUG_ERROR, "CaiHongSec: abl x0=0x%lx x1=0x%lx x2=0x%lx saved=0x%lx\n",
          gCaihongAblFdt, gCaihongBootBase, gCaihongBootSpan, mCaihongSavedFdt));

  // Initialize Debug Agent
  InitializeDebugAgent (DEBUG_AGENT_INIT_POSTMEM_SEC, NULL, NULL);
  SaveAndSetDebugTimerInterrupt (TRUE);
#endif

  // iter3.31：PlatformInitialize 从 SecMain 首行移到此处（ClearFrameBuffer
  //   之后）。run#65 裁决：PrintFirmwareVersion→ClearFrameBuffer 会 ZeroMem
  //   整个 Display_Reserved（0xD5100000/0x2B00000），iter3.30 的 SMMU stash
  //   恰写在该区内而被随之抹去（照片报 "stash ABSENT"）。Sec 阶段无 DMA，
  //   推迟到此处无副作用；SMMU detach 仍早于任何 DXE 外设活动。
  PlatformInitialize ();

  // Initialize Memory
  Status = InitializeMemory ();
  if (EFI_ERROR (Status)) {
    return;
  }

  // Build CPU HOB
  BuildCpuHob (ArmGetPhysicalAddressBits (), PcdGet8 (PcdPrePiCpuIoSize));

  // Set the Boot Mode
  SetBootMode (BOOT_WITH_DEFAULT_SETTINGS);

  // Initialize Platform HOBs
  Status = PlatformPeim ();
  if (EFI_ERROR (Status)) {
    return;   // SecMain is VOID (Mu 约定)；Status 仅用于 DEBUG 流
  }

  // 迭代 3.13：handoff HOB（boot base/span + 保存的 ABL FDT）——DXE 阶段
  // FdtRamManagerLib 经 GUID 0x639ed802 定位并激活开源 RAM 发现。
  {
    UINT64 Handoff[4] = { gCaihongBootBase, gCaihongBootSpan, mCaihongSavedFdt, mCaihongSavedFdtBytes };
    if (BuildGuidDataHob (&mCaihongHandoffGuid, Handoff, sizeof (Handoff)) == NULL) {
      DEBUG ((DEBUG_ERROR, "CaiHongSec: handoff HOB build failed\n"));
    }
  }

  // 迭代 3.16：原始寄存器携带（x0/x1/x2/saved/savedBytes）。
  {
    UINT64 AblRegs[5] = { gCaihongAblFdt, gCaihongBootBase, gCaihongBootSpan, mCaihongSavedFdt, mCaihongSavedFdtBytes };
    if (BuildGuidDataHob (&mCaihongAblRegsGuid, AblRegs, sizeof (AblRegs)) == NULL) {
      DEBUG ((DEBUG_ERROR, "CaiHongSec: abl-regs HOB build failed\n"));
    }
  }

  // Run Library Cconstructors
  ProcessLibraryConstructorList ();

  // Decompress all FVs
  Status = DecompressFirstFv ();
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "Failed to Decompress FV! Status = %r\n", Status));
    return;
  }

  // Load DXE Core
  Status = LoadDxeCoreFromFv (NULL, 0);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "Failed to Load DXE Core! Status = %r\n", Status));
  }
}

VOID
SecEntry (VOID)
{
  // Disable Data Cache
  ArmDisableDataCache ();

  // Invalidate Instruction Cache
  ArmInvalidateInstructionCache ();

  // Enable Instruction Cache
  ArmEnableInstructionCache ();

  // Invalidate Stack & UEFI FD D-Cache
  InvalidateDataCacheRange ((VOID *)FixedPcdGet64 (PcdCPUCoresStackBase), FixedPcdGet32 (PcdCPUCorePrimaryStackSize));
  InvalidateDataCacheRange ((VOID *)FixedPcdGet64 (PcdFdBaseAddress),     FixedPcdGet32 (PcdFdSize));

  // Verify Exception Vector Table
  ASSERT (((UINTN)SecVectorTable & ARM_VECTOR_TABLE_ALIGNMENT) == 0);

  // Enable new Exception Vector Table
  ArmWriteVBar ((UINTN)SecVectorTable);

  // 迭代 3.13：保存 ABL FDT（在任何内存重映射/堆建立之前）。
  CaiHongPreserveAblFdt ();

  // Enter Main SEC Function
  SecMain ();
}
