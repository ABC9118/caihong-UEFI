/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 默认系统设置薄应用（R3 菜单线，批 #102，2026-12-24；
  CHSB2 协议升级，GUI 批，2026-12-26）。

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
       Gate C 页：CHSB2 v2 记录全检通过 / CHSB v1 兼容记录通过 /
         全零（+ Gate B 通过，合体未初始化页）→ 可写；
         其他（垃圾/半写/原厂 ramdisk 字节）→ 拒绝该分区；
       写：CHSB2 v2 记录（magic/ver=2/size=64/target/seq++/
         generation 保留或全零/crc32/reserved 零），只写 4 KiB
         （扇区 73608 起），RMW 按 BlockIo 块粒度；
       校验：回读整页逐字节比对。
    4. 收尾：全部找到的分区都写验证通过 → Print + 3s + 暖重置
       （走原厂 ABL 路径，选择器消费新页）；任一拒绝/失败/零写入
       → Print 原因 + 10s + Shutdown（确定态）。

  依赖：M4 = UEFI 侧 UFS 写活体验证（本应用即 M4 载体）；写路径
  经我方全开源栈 CaiHongUfsHc→UfsPassThru→ScsiDisk→BlockIo。
  GPT 解析/门控纪律参照 tools/combined-boot/windows/bootswitch.ps1
  （自研，双证一致），不复制其代码。

  CHSB2 协议（定案 §2.1 R2 升级 = SunUEFI NEXTv1 语义单页形态）：
  v2 记录 64B = magic 'CHSB'/ver=2/size=64/target/seq u64/
  generation[16]（FD sha256 前 16 字节；本应用保留现有页 generation，
  未绑定页写全零）/crc32（[40,44) 归零整记录）/reserved[20] 零。
  v1 页（magic/target/~target/seq u32）读者兼容映射；任何写者写出
  即升级 v2。过渡语义：仓库现态 v6 选择器读 v2 页 = 安全回落
  Android（不变砖；GUI 批 B 读者闭合后正常消费）。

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
  IEEE CRC32（reflected，与 packer/bootswitch/选择器读者同式）。
**/
STATIC UINT32 ChCrc32 (IN CONST UINT8 *p, IN UINTN n)
{
  UINT32 Crc = 0xFFFFFFFFu;
  for (UINTN i = 0; i < n; ++i) {
    Crc ^= p[i];
    for (UINTN b = 0; b < 8; ++b) {
      Crc = (Crc >> 1) ^ (0xEDB88320u & (0u - (Crc & 1u)));
    }
  }
  return ~Crc;
}

/**
  请求页解析（CHSB2 仲裁 + v1 兼容）。
  返回 0=NONE（无效/垃圾/全零）/1=v1/2=v2；Seq/Generation 仅有效态填充
  （v1 generation 全零 = 未绑定）。Target 不输出（写者不消费当前 target）。
**/
STATIC UINT8 ChParsePage (
  IN  CONST UINT8 *Page,
  OUT UINT64    *Seq,
  OUT UINT8     Generation[CH_COMBINED_GEN_BYTES]
  )
{
  UINT32 Ver, Size, Tgt, CrcStored, CrcCalc;
  UINT64 Seq64;
  BOOLEAN V2Ok;

  *Seq = 0;
  ZeroMem (Generation, CH_COMBINED_GEN_BYTES);

  if (ChReadU32Le (Page + 0) != CH_COMBINED_REQ_MAGIC) {
    return 0;
  }

  /* v2 全检：字段界 + target 界 + reserved 零 + CRC + seq 防回退 */
  Ver  = ChReadU32Le (Page + 4);
  Size = ChReadU32Le (Page + 8);
  Tgt  = ChReadU32Le (Page + 12);
  Seq64 = ChReadU64Le (Page + 16);
  V2Ok = (Ver == CH_COMBINED_REQ_VER2) &&
         (Size == CH_COMBINED_REQ_REC_SIZE) &&
         (Tgt == CH_COMBINED_TARGET_ANDROID || Tgt == CH_COMBINED_TARGET_UEFI);
  if (V2Ok) {
    for (UINTN i = CH_COMBINED_REQ_CRC_OFF + 4; i < CH_COMBINED_REQ_REC_SIZE; ++i) {
      if (Page[i] != 0) {
        V2Ok = FALSE;
        break;
      }
    }
  }
  if (V2Ok) {
    UINT8 Rec[CH_COMBINED_REQ_REC_SIZE];
    CopyMem (Rec, Page, CH_COMBINED_REQ_REC_SIZE);
    ZeroMem (Rec + CH_COMBINED_REQ_CRC_OFF, 4);
    CrcStored = ChReadU32Le (Page + CH_COMBINED_REQ_CRC_OFF);
    CrcCalc = ChCrc32 (Rec, CH_COMBINED_REQ_REC_SIZE);
    if (CrcCalc != CrcStored) {
      V2Ok = FALSE;
    }
  }
  if (V2Ok && Seq64 == 0 && Tgt != CH_COMBINED_TARGET_ANDROID) {
    V2Ok = FALSE;   /* seq=0 仅允许 target=0（防回退） */
  }
  if (V2Ok) {
    *Seq = Seq64;
    CopyMem (Generation, Page + 24, CH_COMBINED_GEN_BYTES);
    return 2;
  }

  /* v1 兼容（magic/target/~target/seq u32） */
  Tgt = ChReadU32Le (Page + 4);
  if ((Tgt == CH_COMBINED_TARGET_ANDROID || Tgt == CH_COMBINED_TARGET_UEFI) &&
      (ChReadU32Le (Page + 8) == (Tgt ^ 0xFFFFFFFFu))) {
    *Seq = ChReadU32Le (Page + 12);
    return 1;
  }
  return 0;
}

/**
  构造 CHSB2 v2 页（64B 记录 + 零填充）。Generation=NULL = 全零（未绑定）。
**/
STATIC VOID ChBuildPageV2 (
  IN  UINT8   Target,
  IN  UINT64  Seq,
  IN  CONST UINT8 *Generation,
  OUT UINT8   Page[CH_COMBINED_REQ_SIZE]
  )
{
  UINT32 V;
  UINT8  Rec[CH_COMBINED_REQ_REC_SIZE];

  ZeroMem (Page, CH_COMBINED_REQ_SIZE);
  V = CH_COMBINED_REQ_MAGIC;      CopyMem (Page + 0, &V, 4);
  V = CH_COMBINED_REQ_VER2;       CopyMem (Page + 4, &V, 4);
  V = CH_COMBINED_REQ_REC_SIZE;   CopyMem (Page + 8, &V, 4);
  V = (UINT32)Target;             CopyMem (Page + 12, &V, 4);
  CopyMem (Page + 16, &Seq, sizeof (Seq));
  if (Generation != NULL) {
    CopyMem (Page + 24, Generation, CH_COMBINED_GEN_BYTES);
  }
  CopyMem (Rec, Page, CH_COMBINED_REQ_REC_SIZE);
  ZeroMem (Rec + CH_COMBINED_REQ_CRC_OFF, 4);   /* CRC 域按零计算 */
  V = ChCrc32 (Rec, CH_COMBINED_REQ_REC_SIZE);
  CopyMem (Page + CH_COMBINED_REQ_CRC_OFF, &V, 4);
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
  BOOLEAN ValidPage, ZeroPage, Writable;
  UINT8  NewPage[CH_COMBINED_REQ_SIZE];
  UINT64 NewSeq;
  UINT8  Code1[4];
  UINT8  CurGen[CH_COMBINED_GEN_BYTES];
  UINT8  Parsed;
  UINT64 CurSeq;
  INT32  Off;
  UINT64 TargetRel;
  UINT8  Sig[8];

  // Gate D 尺寸
  if ((Part->LastLBA - Part->FirstLBA + 1) * 512 <
      (UINT64)CH_COMBINED_KERNEL_SIZE + CH_COMBINED_REQ_SIZE) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: gate D size fail (slot too small)\n"));
  Print (L"CH SetDefault: %s too small for combined image - skipped\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  Status = gBS->HandleProtocol (Part->DiskHandle, &gEfiBlockIoProtocolGuid, (VOID **)&Blk);
  if (EFI_ERROR (Status) || Blk->Media == NULL) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: BlockIo handle fail %r\n", Status));
    return Status;
  }

  // Gate A：boot image 头 magic
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512, 8, Sig)) ||
      CompareMem (Sig, CH_COMBINED_BOOT_MAGIC, 8) != 0) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: gate A ANDROID! magic fail\n"));
  Print (L"CH SetDefault: %s not a boot image (ANDROID! missing) - skipped\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  // Gate B：code1 = B/BL 且目标落合体布局区（原厂 code1 → stext 落区外）
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + CH_COMBINED_KERNEL_DATA_OFF + CH_COMBINED_CODE1_OFF, 4, Code1))) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: gate B code1 read fail\n"));
    return EFI_DEVICE_ERROR;
  }
  {
    UINT32 W = ChReadU32Le (Code1);
    if ((W & 0xFC000000u) != 0x14000000u && (W & 0xFC000000u) != 0x94000000u) {
      DEBUG ((DEBUG_ERROR, "CHSetDefault: gate B code1 not B/BL (stock?)\n"));
      Print (L"CH SetDefault: %s code1 not B/BL (stock image?) - skipped\n", Part->Name);
      return EFI_UNSUPPORTED;
    }
    Off = (INT32)((W & 0x03FFFFFFu) << 2);   // imm26<<2，符号扩展经 INT32
    TargetRel = (UINT64)((INT64)0x100C + Off);   // PC = code1 地址 + 4
    if (TargetRel < CH_COMBINED_ZONE_BASE || TargetRel >= CH_COMBINED_KERNEL_SIZE) {
      DEBUG ((DEBUG_ERROR, "CHSetDefault: gate B code1 target 0x%lx outside zone\n", (UINT64)TargetRel));
      Print (L"CH SetDefault: %s code1 target 0x%lx outside combined zone - skipped\n", Part->Name, (UINT64)TargetRel);
      return EFI_UNSUPPORTED;
    }
  }

  // Gate C：请求页现状（CHSB2 v2 全检 / v1 兼容 / 全零+合体特征）
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                              CH_COMBINED_REQ_SIZE, Page))) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: gate C page read fail\n"));
    return EFI_DEVICE_ERROR;
  }
  Parsed = ChParsePage (Page, &CurSeq, CurGen);
  ValidPage = (Parsed != 0);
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
    DEBUG ((DEBUG_ERROR, "CHSetDefault: gate C page invalid/garbage - refused\n"));
    Print (L"CH SetDefault: %s request page invalid/garbage - refused (selector fallback-to-Android semantics preserved)\n", Part->Name);
    return EFI_UNSUPPORTED;
  }

  // 构造新页（CHSB2 v2：seq 递增；无效页 seq=1；generation 保留/未绑定零）
  NewSeq = ValidPage ? ((CurSeq + 1) & CH_COMBINED_SEQ2_MASK) : 1ull;
  ChBuildPageV2 (Target, NewSeq, (Parsed == 2) ? CurGen : NULL, NewPage);

  // 写（只动 4 KiB）+ 回读校验
  Status = ChWriteBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                         CH_COMBINED_REQ_SIZE, NewPage);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: write failed %r\n", Status));
    Print (L"CH SetDefault: %s write failed %r\n", Part->Name, Status);
    return Status;
  }
  if (EFI_ERROR (ChReadBytes (Blk, Part->FirstLBA * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
                              CH_COMBINED_REQ_SIZE, Verify))) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: readback read failed\n"));
    Print (L"CH SetDefault: %s readback failed\n", Part->Name);
    return EFI_DEVICE_ERROR;
  }
  if (CompareMem (Verify, NewPage, CH_COMBINED_REQ_SIZE) != 0) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: readback mismatch - NOT confirmed\n"));
    Print (L"CH SetDefault: %s readback mismatch - NOT confirmed\n", Part->Name);
    return EFI_DEVICE_ERROR;
  }

  DEBUG ((DEBUG_ERROR, "CHSetDefault: page written target=%d seq=%llu proto=%d\n",
          (UINTN)Target, NewSeq, (UINTN)Parsed));
  Print (L"CH SetDefault: %s page written (CHSB2 target=%d seq=%llu proto=%d)\n",
         Part->Name, (UINTN)Target, NewSeq, (UINTN)Parsed);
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
  DEBUG ((DEBUG_ERROR, "CHSetDefault: entry (M4 carrier, BDS context)\n"));

  Print (L"CH SetDefault: identifying boot option...\n");
  if (!ChFindOwnBootOption (&Target)) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: identify failed (boot option/OptionalData invalid) - refuse\n"));
  Print (L"CH SetDefault: boot option or OptionalData invalid - refuse to write\n");
    goto Refuse;
  }
  Print (L"CH SetDefault: target=%d (CHSB2 request page, both slots)\n", (UINTN)Target);
  DEBUG ((DEBUG_ERROR, "CHSetDefault: identified target=%d\n", (UINTN)Target));

  Status = ChLocateBootParts (Parts, &PartCount);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: GPT locate failed %r - refuse\n", Status));
    Print (L"CH SetDefault: no boot_a/boot_b GPT partitions found (%r) - refuse\n", Status);
    goto Refuse;
  }

  for (i = 0; i < PartCount; i++) {
    Found++;
    if (!EFI_ERROR (ChWriteRequestPage (&Parts[i], Target))) {
      Ok++;
    }
  }

  DEBUG ((DEBUG_ERROR, "CHSetDefault: %d slot(s) found, %d written\n", (UINTN)Found, (UINTN)Ok));
  if (Ok == Found && Found > 0) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: all slots verified, warm reset now\n"));
    Print (L"CH SetDefault: %d slot(s) updated; warm reset (ABL path, selector consumes new page)\n", Ok);
    gBS->Stall (3000000);
    gRT->ResetSystem (EfiResetWarm, EFI_SUCCESS, 0, NULL);
    CpuDeadLoop ();
  }
  if (Ok > 0) {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: partial write %d/%d - shutdown (split-brain guard)\n", (UINTN)Ok, (UINTN)Found));
    Print (L"CH SetDefault: partial write (%d/%d) - shutdown to avoid split-brain\n", Ok, Found);
  } else {
    DEBUG ((DEBUG_ERROR, "CHSetDefault: no page written - device unchanged\n"));
    Print (L"CH SetDefault: no page written - device unchanged\n");
  }

Refuse:
  DEBUG ((DEBUG_ERROR, "CHSetDefault: refuse path, shutdown in 10s\n"));
  gBS->Stall (10000000);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  CpuDeadLoop ();
  return EFI_SUCCESS;   // 不可达
}
