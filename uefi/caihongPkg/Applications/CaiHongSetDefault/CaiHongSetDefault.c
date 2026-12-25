/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 默认系统设置薄应用（R3 菜单线，批 #102，2026-12-24）。

  定位：FV 驻留 UEFI 应用（UEFI_APPLICATION），经 Boot#### 动作型
  条目（CATEGORY_APP）从 BDS 菜单启动——不在默认自动启动序列。
  参数化：单一 FV 应用 + 两个 Boot#### 条目，OptionalData 首字节
  ASCII '0'/'1' = 合体 boot 请求页 target（MsBootOptionsLib
  "SSD"/"USB" OptionalData 先例同款风格）。

  执行流程（含失败语义——拒绝优先，不变砖）：
    1. 自识别：遍历 BootOrder/Boot####，按 FilePath 匹配本镜像
       LoadedImage->FilePath，读 OptionalData 首字节；
       匹配失败/非法 → 拒绝（不写）；
    2. 定位：自解析 GPT（BlockIo 磁盘句柄，不依赖 PartitionDxe
       命名 API），按分区名 boot_a/boot_b 收集（双槽——拍板⑦）；
    3. 逐分区三重门控 + 写页 + 回读：
       Gate D 尺寸：分区 ≥ CH_COMBINED_KERNEL_SIZE + 页；
       Gate A 头：分区 LBA 0 == "ANDROID!"；
       Gate B 合体特征：code1（Image+0x08）为 B/BL 且跳转目标
         落合体布局区 [0x2400000, kernel_size)——原厂 code1 目标
         stext +0x1C3AFC4 落区外，判别原厂/合体；
       Gate C 页：CHSB magic + target/~target 自洽 → 可写；
         或全零 + Gate B 通过（合体未初始化页）→ 可写；
         其他（垃圾/半写/原厂 ramdisk 字节）→ 拒绝该分区；
       写：magic/target/~target/seq++（bootswitch.ps1 同款），
         只写 4 KiB（扇区 73608 起），RMW 按 BlockIo 块粒度；
       校验：回读逐字节比对。
    4. 收尾：全部找到的分区都写验证通过 → Print + 3s + 暖重置
       （走原厂 ABL 路径，选择器消费新页）；任一拒绝/失败/零写入
       → Print 原因 + 10s + Shutdown（确定态）。

  依赖：M4 = UEFI 侧 UFS 写活体验证（本应用即 M4 载体）；写路径
  经我方全开源栈 CaiHongUfsHc→UfsPassThru→ScsiDisk→BlockIo。
  GPT 解析/门控纪律参照 tools/combined-boot/windows/bootswitch.ps1
  （自研，双证一致），不复制其代码。

  并发注意：本应用不经 DXE 派发（Boot#### 启动），BDS 期运行；
  UFS doorbell write guard（G7）当前未启用——bring-up 需写，
  写纪律=仅请求页 4 KiB（bootswitch 同款）。
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>

#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
#include <Protocol/LoadedImage.h>

#include <Guid/GlobalVariable.h>

#include "../../Include/CombinedBoot.h"

#define CH_SETDEFAULT_MAX_DISKS     8
#define CH_SETDEFAULT_MAX_PARTS     16

typedef struct {
  EFI_HANDLE DiskHandle;
  UINT64     FirstLBA;
  UINT64     LastLBA;
  CHAR16     Name[8];
} CH_BOOT_PART;

/**
  小端 u32/u64 读取（请求页/GPT 头字段）。
**/
STATIC UINT32 ChReadU32Le (IN CONST UINT8 *p)
{
  return (UINT32)p[0] | ((UINT32)p[1] << 8) | ((UINT32)p[2] << 16) | ((UINT32)p[3] << 24);
}

STATIC UINT64 ChReadU64Le (IN CONST UINT8 *p)
{
  return (UINT64)p[0] | ((UINT64)p[1] << 8) | ((UINT64)p[2] << 16) | ((UINT64)p[3] << 24) |
         ((UINT64)p[4] << 32) | ((UINT64)p[5] << 40) | ((UINT64)p[6] << 48) | ((UINT64)p[7] << 56);
}

/**
  块粒度字节读写（BlockIo LBA = Media->BlockSize 单位；本应用所有
  偏移按 512B 语义，经包含块读取 + 切片拷贝兼容任意 BlockSize；
  写 = 读改全块 + 写回）。
**/
STATIC EFI_STATUS ChReadBytes (
  IN  EFI_BLOCK_IO_PROTOCOL *Blk,
  IN  UINT64                ByteOffset,
  IN  UINTN                 Size,
  OUT VOID                  *Buf
  )
{
  UINT32  BlockSize;
  UINT64  StartBlock;
  UINT64  EndBlock;
  UINT8   *Scratch;
  EFI_STATUS Status;

  if (Blk->Media == NULL || Size == 0) {
    return EFI_INVALID_PARAMETER;
  }
  BlockSize = Blk->Media->BlockSize;
  StartBlock = ByteOffset / BlockSize;
  EndBlock   = (ByteOffset + Size - 1) / BlockSize;

  Scratch = AllocatePool ((UINTN)(EndBlock - StartBlock + 1) * BlockSize);
  if (Scratch == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  Status = Blk->ReadBlocks (Blk, Blk->Media->MediaId, StartBlock,
                            (UINTN)(EndBlock - StartBlock + 1) * BlockSize, Scratch);
  if (!EFI_ERROR (Status)) {
    CopyMem (Buf, Scratch + (UINTN)(ByteOffset % BlockSize), Size);
  }
  FreePool (Scratch);
  return Status;
}

STATIC EFI_STATUS ChWriteBytes (
  IN EFI_BLOCK_IO_PROTOCOL *Blk,
  IN UINT64                ByteOffset,
  IN UINTN                 Size,
  IN CONST VOID            *Buf
  )
{
  UINT32  BlockSize;
  UINT64  StartBlock;
  UINT64  EndBlock;
  UINT8   *Scratch;
  EFI_STATUS Status;

  if (Blk->Media == NULL || Size == 0) {
    return EFI_INVALID_PARAMETER;
  }
  if (Blk->Media->ReadOnly) {
    return EFI_WRITE_PROTECTED;
  }
  BlockSize = Blk->Media->BlockSize;
  StartBlock = ByteOffset / BlockSize;
  EndBlock   = (ByteOffset + Size - 1) / BlockSize;

  Scratch = AllocatePool ((UINTN)(EndBlock - StartBlock + 1) * BlockSize);
  if (Scratch == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  // 读改全块（RMW）→ 只改目标切片 → 写回 → Flush
  Status = Blk->ReadBlocks (Blk, Blk->Media->MediaId, StartBlock,
                            (UINTN)(EndBlock - StartBlock + 1) * BlockSize, Scratch);
  if (!EFI_ERROR (Status)) {
    CopyMem (Scratch + (UINTN)(ByteOffset % BlockSize), Buf, Size);
    Status = Blk->WriteBlocks (Blk, Blk->Media->MediaId, StartBlock,
                               (UINTN)(EndBlock - StartBlock + 1) * BlockSize, Scratch);
    if (!EFI_ERROR (Status)) {
      Blk->FlushBlocks (Blk);
    }
  }
  FreePool (Scratch);
  return Status;
}

/**
  自识别：遍历 BootOrder → Boot####，按 FilePath 匹配本镜像，
  读 OptionalData 首字节（'0'/'1'）。
  匹配算法 = 标准 EDK2 模式（Boot#### 变量解析；FilePath 逐字节
  比对——Boot#### 的 FilePath 与本镜像 LoadedImage->FilePath
  同为 FvFile 设备路径）。
**/
STATIC BOOLEAN ChFindOwnBootOption (OUT UINT8 *Target)
{
  EFI_STATUS                Status;
  EFI_LOADED_IMAGE_PROTOCOL *Img;
  EFI_DEVICE_PATH_PROTOCOL  *OwnPath;
  UINTN                     OwnSize;
  UINT8                     *Order = NULL;
  UINTN                     OrderSize = 0;
  UINTN                     i;
  BOOLEAN                   Found = FALSE;

  Status = gBS->HandleProtocol (gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&Img);
  if (EFI_ERROR (Status) || Img->FilePath == NULL) {
    return FALSE;
  }
  OwnPath = Img->FilePath;
  OwnSize = GetDevicePathSize (OwnPath);

  // BootOrder 尺寸
  Status = gRT->GetVariable (L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || OrderSize == 0 || (OrderSize & 1) != 0) {
    return FALSE;
  }
  Order = AllocatePool (OrderSize);
  if (Order == NULL) {
    return FALSE;
  }
  if (EFI_ERROR (gRT->GetVariable (L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderSize, Order))) {
    goto Done;
  }

  for (i = 0; i + 1 < OrderSize && !Found; i += 2) {
    UINT16     Num = (UINT16)(Order[i] | (Order[i + 1] << 8));
    CHAR16     VarName[16];
    UINT8      *Data = NULL;
    UINTN      DataSize = 0;
    UINTN      DescBytes;
    UINT16     FilePathListLength;
    UINTN      OptOffset;
    UINT8      *Opt;

    UnicodeSPrint (VarName, sizeof (VarName), L"Boot%04x", Num);
    Status = gRT->GetVariable (VarName, &gEfiGlobalVariableGuid, NULL, &DataSize, NULL);
    if (Status != EFI_BUFFER_TOO_SMALL || DataSize < 6) {
      continue;
    }
    Data = AllocatePool (DataSize);
    if (Data == NULL) {
      continue;
    }
    if (EFI_ERROR (gRT->GetVariable (VarName, &gEfiGlobalVariableGuid, NULL, &DataSize, Data))) {
      FreePool (Data);
      continue;
    }

    // EFI_LOAD_OPTION：Attributes(u32) FilePathListLength(u16) Description(UTF16,NUL) FilePath OptionalData
    FilePathListLength = (UINT16)(Data[4] | (Data[5] << 8));
    DescBytes = 0;
    while (Data + 8 + DescBytes + 1 < Data + DataSize &&
           (Data[8 + DescBytes] != 0 || Data[9 + DescBytes] != 0)) {
      DescBytes += 2;
    }
    DescBytes += 2;   // 含 NUL
    if (8 + DescBytes + FilePathListLength > DataSize) {
      FreePool (Data);
      continue;
    }
    OptOffset = 8 + DescBytes + FilePathListLength;
    Opt       = Data + OptOffset;

    if (FilePathListLength == OwnSize &&
        CompareMem (Data + 8 + DescBytes, OwnPath, OwnSize) == 0) {
      if (DataSize >= OptOffset + 1 && (Opt[0] == '0' || Opt[0] == '1')) {
        *Target = (UINT8)(Opt[0] - '0');
        Found = TRUE;
      }
      FreePool (Data);
      break;
    }
    FreePool (Data);
  }

Done:
  FreePool (Order);
  return Found;
}

/**
  GPT 自解析：遍历 BlockIo 句柄，磁盘头 "EFI PART" → 解析分区表，
  按名收集 boot_a/boot_b（UTF-16LE 名，36 字符槽）。
  不依赖 PartitionDxe 子句柄（其无分区名 API），磁盘句柄 raw 读写
  与 bootswitch.ps1 同纪律。
**/
STATIC EFI_STATUS ChLocateBootParts (OUT CH_BOOT_PART *Parts, OUT UINTN *PartCount)
{
  EFI_STATUS Status;
  EFI_HANDLE *Handles = NULL;
  UINTN      HandleCount = 0;
  UINTN      i, e;

  *PartCount = 0;
  ZeroMem (Parts, CH_SETDEFAULT_MAX_PARTS * sizeof (*Parts));

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &HandleCount, &Handles);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (i = 0; i < HandleCount && *PartCount < CH_SETDEFAULT_MAX_PARTS; i++) {
    EFI_BLOCK_IO_PROTOCOL *Blk;
    UINT8                 Hdr[512];
    UINT64                EntryLBA;
    UINT32                NumEntries, EntrySize;
    UINT8                 *Entries;

    Status = gBS->HandleProtocol (Handles[i], &gEfiBlockIoProtocolGuid, (VOID **)&Blk);
    if (EFI_ERROR (Status) || Blk->Media == NULL) {
      continue;
    }

    // GPT 头签名（LBA1=偏移 512）。audit BUG-1：旧实现还要求 LBA0（偏移 0）==
    // "EFI PART"——标准 GPT 布局 LBA0=保护性 MBR，两道检查互斥 → 永远零分区 →
    // 本应用动作条目全死（安全失败不变砖）。修复=删 LBA0 检查，单查 LBA1 即正确
    // 过滤（整盘 GPT 句柄通过；PartitionDxe 子句柄 LBA1=FS BPB ≠ "EFI PART" 被滤）。
    if (EFI_ERROR (ChReadBytes (Blk, 512, sizeof (Hdr), Hdr))) {
      continue;
    }
    if (CompareMem (Hdr, CH_COMBINED_GPT_SIGNATURE, 8) != 0) {
      continue;
    }
    if (ChReadU32Le (Hdr + 12) < 92 || ChReadU32Le (Hdr + 12) > 512) {
      continue;   // HeaderSize
    }
    EntryLBA   = ChReadU64Le (Hdr + 72);
    NumEntries = ChReadU32Le (Hdr + 80);
    EntrySize  = ChReadU32Le (Hdr + 84);
    if (EntryLBA < 2 || NumEntries == 0 || NumEntries > 128 || EntrySize != 128) {
      continue;
    }

    Entries = AllocatePool ((UINTN)NumEntries * 128);
    if (Entries == NULL) {
      continue;
    }
    if (EFI_ERROR (ChReadBytes (Blk, EntryLBA * 512, (UINTN)NumEntries * 128, Entries))) {
      FreePool (Entries);
      continue;
    }

    for (e = 0; e < NumEntries; e++) {
      UINT8  *Ent = Entries + e * 128;
      UINTN  j;
      BOOLEAN TypeZero = TRUE;
      BOOLEAN Strict;
      CHAR16 Tmp[8];

      for (j = 0; j < 16; j++) {
        if (Ent[j] != 0) { TypeZero = FALSE; break; }
      }
      if (TypeZero) {
        continue;   // 空条目
      }
      // 分区名 UTF-16LE @+56, 72B；严格匹配：前 6 字符命中且
      // 第 7 字符起全 NUL（"boot_a"/"boot_b"，防 boot_aa 族误命中）
      CopyMem (Tmp, Ent + 56, 6 * 2);
      Tmp[6] = 0;
      Strict = (StrCmp (Tmp, L"boot_a") == 0 || StrCmp (Tmp, L"boot_b") == 0);
      if (Strict) {
        for (j = 6; j < 36; j++) {
          if (((CHAR16 *)(Ent + 56))[j] != 0) { Strict = FALSE; break; }
        }
      }
      if (!Strict) {
        continue;
      }
      if (StrCmp (Tmp, L"boot_a") == 0 || StrCmp (Tmp, L"boot_b") == 0) {
        CH_BOOT_PART *P = &Parts[*PartCount];
        P->DiskHandle = Handles[i];
        P->FirstLBA   = ChReadU64Le (Ent + 32);
        P->LastLBA    = ChReadU64Le (Ent + 40);
        CopyMem (P->Name, Tmp, 7 * 2);   // 6 字符 + NUL（Parts 已零初始化）
        (*PartCount)++;
      }
    }
    FreePool (Entries);
  }

  FreePool (Handles);
  return (*PartCount > 0) ? EFI_SUCCESS : EFI_NOT_FOUND;
}

/**
  单分区写页（门控 A/B/C/D + 写 + 回读）。
  返回 EFI_SUCCESS = 写验证通过；否则 Print 原因。
**/
STATIC EFI_STATUS ChWriteRequestPage (IN CH_BOOT_PART *Part, IN UINT8 Target)
{
  EFI_STATUS Status;
  EFI_BLOCK_IO_PROTOCOL *Blk = NULL;
  UINT8 Page[CH_COMBINED_REQ_SIZE];
  UINT8 Verify[CH_COMBINED_REQ_SIZE];
  UINT32 Magic, Tgt, Inv, Seq;
  BOOLEAN ValidPage, ZeroPage, Writable;
  UINT8  NewPage[CH_COMBINED_REQ_SIZE];
  UINT32 NewSeq;
  UINT8  Code1[4];
  INT32  Off;
  UINT64 TargetRel;
  UINT8  Sig[8];

  // Gate D 尺寸
  if ((Part->LastLBA - Part->FirstLBA + 1) * 512 <
      (UINT64)CH_COMBINED_KERNEL_SIZE + CH_COMBINED_REQ_SIZE) {
    Print (L"CH SetDefault: %s too small for combined image - skipped\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  Status = gBS->HandleProtocol (Part->DiskHandle, &gEfiBlockIoProtocolGuid, (VOID **)&Blk);
  if (EFI_ERROR (Status) || Blk->Media == NULL) {
    return Status;
  }

  // Gate A：boot image 头 magic
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512, 8, Sig)) ||
      CompareMem (Sig, CH_COMBINED_BOOT_MAGIC, 8) != 0) {
    Print (L"CH SetDefault: %s not a boot image (ANDROID! missing) - skipped\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  // Gate B：code1 = B/BL 且目标落合体布局区（原厂 code1 → stext 落区外）
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + CH_COMBINED_KERNEL_DATA_OFF + CH_COMBINED_CODE1_OFF, 4, Code1))) {
    return EFI_DEVICE_ERROR;
  }
  {
    UINT32 W = ChReadU32Le (Code1);
    if ((W & 0xFC000000u) != 0x14000000u && (W & 0xFC000000u) != 0x94000000u) {
      Print (L"CH SetDefault: %s code1 not B/BL (stock image?) - skipped\n", Part->Name);
      return EFI_UNSUPPORTED;
    }
    Off = (INT32)((W & 0x03FFFFFFu) << 2);   // imm26<<2，符号扩展经 INT32
    TargetRel = (UINT64)((INT64)0x100C + Off);   // PC = code1 地址 + 4
    if (TargetRel < CH_COMBINED_ZONE_BASE || TargetRel >= CH_COMBINED_KERNEL_SIZE) {
      Print (L"CH SetDefault: %s code1 target 0x%lx outside combined zone - skipped\n", Part->Name, (UINT64)TargetRel);
      return EFI_UNSUPPORTED;
    }
  }

  // Gate C：请求页现状
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                              CH_COMBINED_REQ_SIZE, Page))) {
    return EFI_DEVICE_ERROR;
  }
  Magic = ChReadU32Le (Page + 0);
  Tgt   = ChReadU32Le (Page + 4);
  Inv   = ChReadU32Le (Page + 8);
  Seq   = ChReadU32Le (Page + 12);
  ValidPage = (Magic == CH_COMBINED_REQ_MAGIC) &&
              (Tgt == CH_COMBINED_TARGET_ANDROID || Tgt == CH_COMBINED_TARGET_UEFI) &&
              (Inv == (Tgt ^ 0xFFFFFFFFu));
  {
    UINT8 ZeroProbe[16];
    UINTN zi;
    ZeroMem (ZeroProbe, sizeof (ZeroProbe));
    ZeroPage = (CompareMem (Page, ZeroProbe, 16) == 0);   // 前 16B 全零（全零页判据）
    for (zi = 16; zi < CH_COMBINED_REQ_SIZE && ZeroPage; zi++) {
      if (Page[zi] != 0) { ZeroPage = FALSE; }
    }
  }
  Writable = ValidPage || ZeroPage;   // ZeroPage + Gate B 通过 = 合体未初始化页
  if (!Writable) {
    Print (L"CH SetDefault: %s request page invalid/garbage - refused (selector fallback-to-Android semantics preserved)\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  // 构造新页（seq 递增；无效页 seq=1）
  ZeroMem (NewPage, sizeof (NewPage));
  NewSeq = ValidPage ? ((Seq + 1) & CH_COMBINED_SEQ_MASK) : 1u;
  {
    UINT32 V;
    V = CH_COMBINED_REQ_MAGIC; CopyMem (NewPage + 0, &V, 4);
    V = (UINT32)Target;          CopyMem (NewPage + 4, &V, 4);
    V = (UINT32)(Target ^ 0xFFFFFFFFu); CopyMem (NewPage + 8, &V, 4);
    V = NewSeq;                  CopyMem (NewPage + 12, &V, 4);
  }

  // 写（只动 4 KiB）+ 回读校验
  Status = ChWriteBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                         CH_COMBINED_REQ_SIZE, NewPage);
  if (EFI_ERROR (Status)) {
    Print (L"CH SetDefault: %s write failed %r\n", Part->Name, Status);
    return Status;
  }
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                              CH_COMBINED_REQ_SIZE, Verify))) {
    Print (L"CH SetDefault: %s readback failed\n", Part->Name);
    return EFI_DEVICE_ERROR;
  }
  if (CompareMem (Verify, NewPage, CH_COMBINED_REQ_SIZE) != 0) {
    Print (L"CH SetDefault: %s readback mismatch - NOT confirmed\n", Part->Name);
    return EFI_DEVICE_ERROR;
  }

  Print (L"CH SetDefault: %s page written (target=%d seq=%u)\n", Part->Name, (UINTN)Target, NewSeq);
  return EFI_SUCCESS;
}

/**
  入口。
**/
EFI_STATUS
EFIAPI
CaiHongSetDefaultEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS    Status;
  CH_BOOT_PART  Parts[CH_SETDEFAULT_MAX_PARTS];
  UINTN         PartCount = 0;
  UINTN         i;
  UINTN         Found = 0, Ok = 0;
  UINT8         Target = 0xFF;

  (VOID)ImageHandle; (VOID)SystemTable;

  Print (L"CH SetDefault: identifying boot option...\n");
  if (!ChFindOwnBootOption (&Target)) {
    Print (L"CH SetDefault: boot option or OptionalData invalid - refuse to write\n");
    goto Refuse;
  }
  Print (L"CH SetDefault: target=%d (CHSB request page, both slots)\n", (UINTN)Target);

  Status = ChLocateBootParts (Parts, &PartCount);
  if (EFI_ERROR (Status)) {
    Print (L"CH SetDefault: no boot_a/boot_b GPT partitions found (%r) - refuse\n", Status);
    goto Refuse;
  }

  for (i = 0; i < PartCount; i++) {
    Found++;
    if (!EFI_ERROR (ChWriteRequestPage (&Parts[i], Target))) {
      Ok++;
    }
  }

  if (Ok == Found && Found > 0) {
    Print (L"CH SetDefault: %d slot(s) updated; warm reset (ABL path, selector consumes new page)\n", Ok);
    gBS->Stall (3000000);
    gRT->ResetSystem (EfiResetWarm, EFI_SUCCESS, 0, NULL);
    CpuDeadLoop ();
  }
  if (Ok > 0) {
    Print (L"CH SetDefault: partial write (%d/%d) - shutdown to avoid split-brain\n", Ok, Found);
  } else {
    Print (L"CH SetDefault: no page written - device unchanged\n");
  }

Refuse:
  gBS->Stall (10000000);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  CpuDeadLoop ();
  return EFI_SUCCESS;   // 不可达
}
