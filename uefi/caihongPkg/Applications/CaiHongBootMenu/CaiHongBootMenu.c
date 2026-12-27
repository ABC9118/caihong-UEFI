/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

   caihong 图形启动菜单应用（GUI 批，2026-12-26；用户裁定「完全实现
   SunUEFI 图形界面」之 L1 = Mu 原生自研最小图形菜单；2026-12-23 用户
   撤销的上游集成路线维持撤销，本应用即其替代形态，详见定案 §9/§10）。

  接管机制：caihong.dsc PcdBootManagerMenuFile 交换为本应用 FILE_GUID
  （拍板⑤审计闭合模式）→ 三条菜单入口全部重定向：
    - PriorityBoot（开机音量上，KeyCallback SCAN_UP 链，#102 已活证）
    - UnableToBoot 回落（库 fork 已有）
    - Boot#### 菜单项（链自动注册）
  stock BootManagerMenuApp 仍驻 FD（回滚 = dsc 该 PCD 行还原）。

  行为规格（DESIGN-GUI-2026-12-26.md §4.2）：
    1. GOP 定位（ConsoleOutHandle 优先 + LocateProtocol 兜底，PostGopSetup
       同款）；失败 → 文本回落（ConOut 网格 + 同键语义）；
    2. 枚举 EfiBootManagerGetLoadOptions(LoadOptionTypeBoot)：渲染
       ACTIVE 非 HIDDEN；跳过自身（FvFile GUID = 本应用，PcdBootManager-
       MenuFile 交换后 stock 菜单项即本应用，防自递归）；动作条目
       （CATEGORY_APP：CaiHongSetDefault ×2）带动作样式；Linux UKI
       条目由 R3 钩子注册（介质在才出现，stale 自清）；
    3. 默认锚定 = BootOrder 首 ACTIVE CATEGORY_BOOT 且在列表中的项
       （与 BDS BootBootOptions 默认分派语义一致）；超时 =
       PcdPlatformBootTimeOut(3s) → 自动分派默认项；
    4. 渲染：GOP Blt 自绘——品牌区（ChGfxBrand）+ 标题 + CHSB2 只读信息行
       （经 BlockIo 自解析 GPT 读 boot_a/boot_b 请求页，只读）+ 卡片列表
       （动作项 ">>" 前缀，默认项 "* DEFAULT" 标记）+ 底部超时进度条 +
       键提示行；分辨率自适应（480..8192 守卫）；卡片超屏滚动；
    5. 输入：标准 SimpleTextIn（CaiHongSpmiKeys 活证发布）——
       SCAN_UP/DOWN 导航（循环）、CHAR_CARRIAGE_RETURN（电源）确认、
       SCAN_ESC 退出；WaitForKey + 定时器事件双等待（事件身份判定，
       不依赖序号假设）；
    6. 派发：EfiBootManagerBoot(&option)——Windows chainload
       （MsBootPolicy 条目）、动作条目（CaiHongSetDefault 写 CHSB2 +
       暖重置，M4 门控载体）、UKI chainload 全透明；失败 → 错误行 +
       继续循环（stock 菜单类行为）；
    7. ESC = 返回 EFI_SUCCESS（BDS 继续默认启动路径——真机判据项）；
    8. 触摸：后置（用户裁定「先做键，以后再做触摸」）；键循环抽象，
       未来 AbsolutePointer 驱动线接入不改渲染；
    9. 检查点取证色块（CH_BM_CHECKPOINTS，SunUEFI uefi-display 纪律：
       软件渲染≠物理面板）默认 0。

  许可：BSD 新写。设计参照 SunUEFI ProductBootManagerLib/ProductSplash
  （BSD 类）语义自行实现；GPT/页读取纪律参照 CaiHongSetDefault（自研，
  双证一致，不复制其代码）；字体 = 包共享 ChBootMenuFont.h（与 pre-kernel
  选择器 chv_font.h 逐字同表，gen 脚本断言）。

  CI 预避（#104-#107 四轮教训）：UefiApplicationEntryPoint 垫片库必带；
  INF_VERSION=0x00010005；包内相对包含 "../../Include/CombinedBoot.h"；
  PcdGet16 令牌空间 gEfiMdePkgTokenSpaceGuid。
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootManagerLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>

#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleTextIn.h>

#include <Guid/GlobalVariable.h>

#include "../../Include/CombinedBoot.h"
#include "ChBootMenuGfx.h"

#define CH_BM_MAX_OPTIONS     16u
#define CH_BM_CHECKPOINTS     0u      /* 取证色块门控（默认关） */

STATIC CONST EFI_GUID mSelfFileGuid = CH_COMBINED_BOOTMENU_FILE_GUID;

typedef struct {
  EFI_BOOT_MANAGER_LOAD_OPTION Opt;
  BOOLEAN                      Action;    /* CATEGORY_APP（动作型） */
} CH_BM_ITEM;

/* ---------------- 小端读取（页/GPT 头字段） ---------------- */

STATIC UINT32 ChBmReadU32Le (IN CONST UINT8 *p)
{
  return (UINT32)p[0] | ((UINT32)p[1] << 8) | ((UINT32)p[2] << 16) | ((UINT32)p[3] << 24);
}

STATIC UINT64 ChBmReadU64Le (IN CONST UINT8 *p)
{
  return (UINT64)p[0] | ((UINT64)p[1] << 8) | ((UINT64)p[2] << 16) | ((UINT64)p[3] << 24) |
         ((UINT64)p[4] << 32) | ((UINT64)p[5] << 40) | ((UINT64)p[6] << 48) | ((UINT64)p[7] << 56);
}

STATIC UINT32 ChBmCrc32 (IN CONST UINT8 *p, IN UINTN n)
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

/* ---------------- CHSB2 只读行 ---------------- */

/* 页仲裁（与选择器 chv_chsb2 / SetDefault ChParsePage 同语义双证）。
   返回 0=NONE / 1=v1 / 2=v2。 */
STATIC UINT8 ChBmParsePage (
  IN  CONST UINT8 *Page,
  OUT UINT8     *Target,
  OUT UINT64    *Seq,
  OUT UINT8     Generation[CH_COMBINED_GEN_BYTES]
  )
{
  UINT32 Ver, Size, Tgt, CrcStored, CrcCalc;
  UINT64 Seq64;
  BOOLEAN V2Ok;

  *Target = 0xFFu;
  *Seq = 0;
  ZeroMem (Generation, CH_COMBINED_GEN_BYTES);
  if (Page == NULL) return 0;

  if (ChBmReadU32Le (Page + 0) != CH_COMBINED_REQ_MAGIC) return 0;

  /* v2 全检：字段界 + target 界 + reserved 零 + CRC + seq 防回退 */
  Ver   = ChBmReadU32Le (Page + 4);
  Size  = ChBmReadU32Le (Page + 8);
  Tgt   = ChBmReadU32Le (Page + 12);
  Seq64 = ChBmReadU64Le (Page + 16);
  V2Ok = (Ver == CH_COMBINED_REQ_VER2) &&
         (Size == CH_COMBINED_REQ_REC_SIZE) &&
         (Tgt == CH_COMBINED_TARGET_ANDROID || Tgt == CH_COMBINED_TARGET_UEFI);
  if (V2Ok) {
    for (UINTN i = CH_COMBINED_REQ_CRC_OFF + 4; i < CH_COMBINED_REQ_REC_SIZE; ++i) {
      if (Page[i] != 0) { V2Ok = FALSE; break; }
    }
  }
  if (V2Ok) {
    UINT8 Rec[CH_COMBINED_REQ_REC_SIZE];
    CopyMem (Rec, Page, CH_COMBINED_REQ_REC_SIZE);
    ZeroMem (Rec + CH_COMBINED_REQ_CRC_OFF, 4);
    CrcStored = ChBmReadU32Le (Page + CH_COMBINED_REQ_CRC_OFF);
    CrcCalc = ChBmCrc32 (Rec, CH_COMBINED_REQ_REC_SIZE);
    if (CrcCalc != CrcStored) V2Ok = FALSE;
  }
  if (V2Ok && Seq64 == 0 && Tgt != CH_COMBINED_TARGET_ANDROID) V2Ok = FALSE;
  if (V2Ok) {
    *Target = (UINT8)Tgt;
    *Seq = Seq64;
    CopyMem (Generation, Page + 24, CH_COMBINED_GEN_BYTES);
    return 2;
  }

  /* v1 兼容（magic/target/~target/seq u32） */
  Tgt = ChBmReadU32Le (Page + 4);
  if ((Tgt == CH_COMBINED_TARGET_ANDROID || Tgt == CH_COMBINED_TARGET_UEFI) &&
      (ChBmReadU32Le (Page + 8) == (Tgt ^ 0xFFFFFFFFu))) {
    *Target = (UINT8)Tgt;
    *Seq = ChBmReadU32Le (Page + 12);
    return 1;
  }
  return 0;
}

STATIC EFI_STATUS ChBmReadBytes (
  IN  EFI_BLOCK_IO_PROTOCOL *Blk,
  IN  UINT64                ByteOffset,
  IN  UINTN                 Size,
  OUT VOID                  *Buf
  )
{
  UINT32  BlockSize;
  UINT64  StartBlock, EndBlock;
  UINT8   *Scratch;
  EFI_STATUS Status;

  if (Blk == NULL || Blk->Media == NULL || Size == 0) return EFI_INVALID_PARAMETER;
  BlockSize = Blk->Media->BlockSize;
  StartBlock = ByteOffset / BlockSize;
  EndBlock   = (ByteOffset + Size - 1) / BlockSize;
  Scratch = AllocatePool ((UINTN)(EndBlock - StartBlock + 1) * BlockSize);
  if (Scratch == NULL) return EFI_OUT_OF_RESOURCES;
  Status = Blk->ReadBlocks (Blk, Blk->Media->MediaId, StartBlock,
                            (UINTN)(EndBlock - StartBlock + 1) * BlockSize, Scratch);
  if (!EFI_ERROR (Status)) {
    CopyMem (Buf, Scratch + (UINTN)(ByteOffset % BlockSize), Size);
  }
  FreePool (Scratch);
  return Status;
}

/* 请求页只读行：boot_a/boot_b 双槽首个有效页（GPT/门控纪律 = SetDefault
   同款自研双证，不复制其代码）。只读失败非致命（信息行 UNKNOWN）。 */
STATIC UINT8 ChBmReadPreKernelDefault (
  OUT UINT8  *Target,
  OUT UINT64 *Seq,
  OUT UINT8  Generation[CH_COMBINED_GEN_BYTES],
  OUT UINTN  *Slot
  )
{
  EFI_HANDLE *Handles = NULL;
  UINTN      HandleCount = 0, i, e;
  EFI_STATUS Status;
  UINT8      Page[CH_COMBINED_REQ_SIZE];
  UINT8      Hdr[512];
  UINT8      Parsed;

  *Target = 0xFFu; *Seq = 0; *Slot = 0;
  ZeroMem (Generation, CH_COMBINED_GEN_BYTES);

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &HandleCount, &Handles);
  if (EFI_ERROR (Status)) return 0;

  for (i = 0; i < HandleCount; i++) {
    EFI_BLOCK_IO_PROTOCOL *Blk;
    UINT64 EntryLBA;
    UINT32 NumEntries, EntrySize;
    UINT8  *Entries;

    Status = gBS->HandleProtocol (Handles[i], &gEfiBlockIoProtocolGuid, (VOID **)&Blk);
    if (EFI_ERROR (Status) || Blk == NULL || Blk->Media == NULL) continue;
    if (EFI_ERROR (ChBmReadBytes (Blk, 512, sizeof (Hdr), Hdr))) continue;
    if (CompareMem (Hdr, CH_COMBINED_GPT_SIGNATURE, 8) != 0) continue;
    if (ChBmReadU32Le (Hdr + 12) < 92 || ChBmReadU32Le (Hdr + 12) > 512) continue;
    EntryLBA   = ChBmReadU64Le (Hdr + 72);
    NumEntries = ChBmReadU32Le (Hdr + 80);
    EntrySize  = ChBmReadU32Le (Hdr + 84);
    if (EntryLBA < 2 || NumEntries == 0 || NumEntries > 128 || EntrySize != 128) continue;
    Entries = AllocatePool ((UINTN)NumEntries * 128);
    if (Entries == NULL) continue;
    if (EFI_ERROR (ChBmReadBytes (Blk, EntryLBA * 512, (UINTN)NumEntries * 128, Entries))) {
      FreePool (Entries);
      continue;
    }
    for (e = 0; e < NumEntries; e++) {
      UINT8  *Ent = Entries + e * 128;
      UINTN  j;
      BOOLEAN TypeZero = TRUE, Strict, IsA;
      CHAR16 Tmp[8];

      for (j = 0; j < 16; j++) { if (Ent[j] != 0) { TypeZero = FALSE; break; } }
      if (TypeZero) continue;
      CopyMem (Tmp, Ent + 56, 6 * 2);
      Tmp[6] = 0;
      IsA = (StrCmp (Tmp, L"boot_a") == 0);
      Strict = IsA || (StrCmp (Tmp, L"boot_b") == 0);
      if (Strict) {
        for (j = 6; j < 36; j++) {
          if (((CHAR16 *)(Ent + 56))[j] != 0) { Strict = FALSE; break; }
        }
      }
      if (!Strict) continue;
      if (EFI_ERROR (ChBmReadBytes (Blk,
              ChBmReadU64Le (Ent + 32) * 512 + (UINT64)CH_COMBINED_REQ_LBA * 512,
              CH_COMBINED_REQ_SIZE, Page))) {
        continue;   /* 本槽读失败 = 试下一槽 */
      }
      Parsed = ChBmParsePage (Page, Target, Seq, Generation);
      if (Parsed != 0) {
        *Slot = IsA ? 0u : 1u;
        FreePool (Entries);
        FreePool (Handles);
        return Parsed;
      }
    }
    FreePool (Entries);
  }
  FreePool (Handles);
  return 0;
}

/* ---------------- 选项收集/锚定 ---------------- */

STATIC BOOLEAN ChBmIsSelfOption (IN EFI_DEVICE_PATH_PROTOCOL *FilePath)
{
  EFI_DEVICE_PATH_PROTOCOL *Dp;
  if (FilePath == NULL) return FALSE;
  Dp = FilePath;
  while (!IsDevicePathEnd (Dp)) {
    if (DevicePathType (Dp) == MEDIA_DEVICE_PATH &&
        DevicePathSubType (Dp) == MEDIA_PIWG_FW_FILE_DP) {
      MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *Node = (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)Dp;
      if (CompareGuid (&Node->FvFileName, &mSelfFileGuid)) return TRUE;
    }
    Dp = NextDevicePathNode (Dp);
  }
  return FALSE;
}

/* 浅持：Options 数组（内部缓冲所有权属 EfiBootManagerGetLoadOptions，
   Exit 路径统一 EfiBootManagerFreeLoadOptions 释放）。 */
STATIC EFI_STATUS ChBmCollectOptions (
  OUT EFI_BOOT_MANAGER_LOAD_OPTION **Options,
  OUT UINTN *OptionCount,
  OUT CH_BM_ITEM *Items,
  OUT UINTN *Count
  )
{
  UINTN i, n = 0;

  *Count = 0;
  *Options = EfiBootManagerGetLoadOptions (OptionCount, LoadOptionTypeBoot);
  if (*Options == NULL) return EFI_NOT_FOUND;

  for (i = 0; i < *OptionCount && n < CH_BM_MAX_OPTIONS; i++) {
    if (((*Options)[i].Attributes & LOAD_OPTION_ACTIVE) == 0) continue;
    if (((*Options)[i].Attributes & LOAD_OPTION_HIDDEN) != 0) continue;
    if (ChBmIsSelfOption ((*Options)[i].FilePath)) continue;   /* PCD 交换后防自递归 */
    Items[n].Opt = (*Options)[i];
    Items[n].Action = (((*Options)[i].Attributes & LOAD_OPTION_CATEGORY) ==
                       LOAD_OPTION_CATEGORY_APP);
    ++n;
  }
  DEBUG ((DEBUG_INFO, "CHBM: enumerated %u/%u boot options (self/hidden/inactive filtered)\n",
          (UINTN)n, (UINTN)*OptionCount));
  if (n == 0) {
    EfiBootManagerFreeLoadOptions (*Options, *OptionCount);
    *Options = NULL;
    return EFI_NOT_FOUND;
  }
  *Count = n;
  return EFI_SUCCESS;
}

/* 默认锚定 = BootOrder 首 ACTIVE CATEGORY_BOOT 且在列表中的项（BDS 默认
   分派语义同款）；失败回落 0。 */
STATIC UINTN ChBmAnchorDefault (IN CH_BM_ITEM *Items, IN UINTN Count)
{
  EFI_STATUS Status;
  UINT8 *Order = NULL;
  UINTN OrderSize = 0, i, j;
  UINT16 Num;

  Status = gRT->GetVariable (L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL || OrderSize == 0 || (OrderSize & 1) != 0) return 0;
  Order = AllocatePool (OrderSize);
  if (Order == NULL) return 0;
  if (EFI_ERROR (gRT->GetVariable (L"BootOrder", &gEfiGlobalVariableGuid, NULL, &OrderSize, Order))) {
    FreePool (Order);
    return 0;
  }
  for (i = 0; i + 1 < OrderSize; i += 2) {
    Num = (UINT16)(Order[i] | (Order[i + 1] << 8));
    for (j = 0; j < Count; j++) {
      if (Items[j].Opt.OptionNumber == Num &&
          (Items[j].Opt.Attributes & LOAD_OPTION_CATEGORY) != LOAD_OPTION_CATEGORY_APP) {
        FreePool (Order);
        return j;
      }
    }
  }
  FreePool (Order);
  return 0;
}

STATIC VOID ChBmUtf16ToAscii (OUT CHAR8 *Dst, IN UINTN DstSize, IN CONST CHAR16 *Src)
{
  UINTN i = 0;
  if (DstSize == 0) return;
  if (Src == NULL) { Dst[0] = 0; return; }
  while (Src[i] != 0 && i + 1 < DstSize) {
    Dst[i] = (Src[i] < 0x80) ? (CHAR8)Src[i] : '?';
    ++i;
  }
  Dst[i] = 0;
}

/* ---------------- 图形渲染 ---------------- */

#define CH_BM_RGB_WHITE   0xFFFFFFu
#define CH_BM_RGB_TITLE   0x565B63u
#define CH_BM_RGB_MUTE    0x656B75u
#define CH_BM_RGB_EDGE    0x4273E2u
#define CH_BM_RGB_FILL    0xEEF4FFu
#define CH_BM_RGB_FILL_N  0xF8F9FBu
#define CH_BM_RGB_EDGE_N  0xE7EAF0u
#define CH_BM_RGB_TEXT    0x383D46u
#define CH_BM_RGB_ACTION  0xB06000u
#define CH_BM_RGB_ERR     0xE94B3Cu
#define CH_BM_RGB_BAR_BG  0xE9EDF3u

STATIC VOID ChBmCheckpoint (IN CH_GFX_CANVAS *C, IN UINT32 Rgb)
{
#if CH_BM_CHECKPOINTS
  if (C != NULL) {
    ChGfxFill (C, 0, 0, C->W, C->H, Rgb);
    gBS->Stall (2000000);
  }
#else
  (VOID)C; (VOID)Rgb;
#endif
}

STATIC VOID ChBmRender (
  IN CH_GFX_CANVAS *C,
  IN CH_BM_ITEM    *Items,
  IN UINTN         Count,
  IN UINTN         Selected,
  IN UINTN         DefaultIdx,
  IN INTN          RemainingTicks,   /* 100ms 拍；<=0 = 无超时 */
  IN CONST CHAR8   *InfoLine,
  IN CONST CHAR8   *ErrLine
  )
{
  UINT32 W = C->W, H = C->H;
  UINT32 CardsTop, CardH, CardStep, Visible, Top, I;
  UINT32 CardX, CardW, LabelScale, MarkScale, HintScale, SecScale;
  UINT32 BarX, BarW, BarY, BarH;
  UINT32 Seconds;
  CHAR8  Label[128];

  ChGfxFill (C, 0, 0, W, H, CH_BM_RGB_WHITE);
  ChGfxBrand (C);
  ChGfxTextCenter (C, H * 42u / 100u, H / 120u + 1u, CH_BM_RGB_TITLE, "SELECT STARTUP");
  ChGfxTextCenter (C, H * 47u / 100u, H / 200u + 2u, CH_BM_RGB_MUTE, InfoLine);

  CardsTop = H * 54u / 100u;
  CardH    = H * 7u / 100u;
  CardStep = CardH + H / 100u;
  Visible  = (H * 88u / 100u - CardsTop) / CardStep;
  if (Visible < 1u) Visible = 1u;
  if (Visible > Count) Visible = (UINT32)Count;
  Top = (Selected > Visible / 2u) ? (UINT32)Selected - Visible / 2u : 0u;
  if (Top + Visible > Count) Top = (UINT32)Count - Visible;
  CardX = W * 8u / 100u;
  CardW = W * 84u / 100u;
  LabelScale = CardH / 14u;
  MarkScale  = CardH / 22u;
  if (LabelScale < 2u) LabelScale = 2u;
  if (MarkScale < 1u) MarkScale = 1u;

  for (I = 0; I < Visible; ++I) {
    UINTN Idx = Top + I;
    UINT32 Y = CardsTop + I * CardStep;
    UINT32 Edge, Fill, Txt, Lw, Lx, Fit;
    BOOLEAN Sel = (Idx == Selected);

    Edge = Sel ? CH_BM_RGB_EDGE : CH_BM_RGB_EDGE_N;
    Fill = Sel ? CH_BM_RGB_FILL : CH_BM_RGB_FILL_N;
    Txt  = Items[Idx].Action ? CH_BM_RGB_ACTION : (Sel ? CH_BM_RGB_EDGE : CH_BM_RGB_TEXT);
    ChGfxFill (C, CardX, Y, CardW, 4u, Edge);
    ChGfxFill (C, CardX, Y + CardH - 4u, CardW, 4u, Edge);
    ChGfxFill (C, CardX, Y + 4u, 4u, CardH - 8u, Edge);
    ChGfxFill (C, CardX + CardW - 4u, Y + 4u, 4u, CardH - 8u, Edge);
    ChGfxFill (C, CardX + 4u, Y + 4u, CardW - 8u, CardH - 8u, Fill);

    if (Items[Idx].Action) {
      Label[0] = '>'; Label[1] = '>'; Label[2] = ' ';
      ChBmUtf16ToAscii (Label + 3, sizeof (Label) - 3, Items[Idx].Opt.Description);
    } else {
      ChBmUtf16ToAscii (Label, sizeof (Label), Items[Idx].Opt.Description);
    }
    Lw = ChGfxTextWidth (Label, LabelScale);
    if (Lw > CardW - 160u) {   /* 超宽守卫：截断 + 省略号 */
      Fit = (CardW - 160u) / (6u * LabelScale);
      if (Fit > 4u && Fit < sizeof (Label)) {
        Label[Fit - 4] = '.'; Label[Fit - 3] = '.'; Label[Fit - 2] = '.'; Label[Fit - 1] = 0;
        Lw = ChGfxTextWidth (Label, LabelScale);
      }
    }
    Lx = CardX + 60u;
    ChGfxText (C, Lx, Y + (CardH - 7u * LabelScale) / 2u, LabelScale, Txt, Label);

    if (Idx == DefaultIdx) {
      UINT32 Mw = ChGfxTextWidth ("* DEFAULT", MarkScale);
      ChGfxText (C, CardX + CardW - 60u - Mw, Y + (CardH - 7u * MarkScale) / 2u,
                 MarkScale, CH_BM_RGB_EDGE, "* DEFAULT");
    }
  }

  Seconds = (RemainingTicks > 0) ? (UINT32)((RemainingTicks + 9) / 10) : 0u;
  SecScale = H / 200u + 2u;
  {
    CHAR8 Sec[32];
    AsciiSPrint (Sec, sizeof (Sec), "AUTO BOOT IN %u", Seconds);
    ChGfxText (C, W * 8u / 100u, H * 90u / 100u, SecScale, CH_BM_RGB_MUTE, Sec);
  }
  BarX = W * 34u / 100u;
  BarW = W * 58u / 100u;
  BarY = H * 91u / 100u;
  BarH = H / 200u + 2u;
  ChGfxFill (C, BarX, BarY, BarW, BarH, CH_BM_RGB_BAR_BG);
  if (RemainingTicks > 0 && PcdGet16 (PcdPlatformBootTimeOut) > 0) {
    UINT32 Filled = BarW * (UINT32)RemainingTicks /
                    (UINT32)(PcdGet16 (PcdPlatformBootTimeOut) * 10u);
    ChGfxFill (C, BarX, BarY, Filled, BarH, CH_BM_RGB_EDGE);
  }
  HintScale = H / 500u + 1u;
  if (ErrLine != NULL && ErrLine[0] != 0) {
    ChGfxTextCenter (C, H * 94u / 100u, HintScale + 1u, CH_BM_RGB_ERR, ErrLine);
  } else {
    ChGfxTextCenter (C, H * 94u / 100u, HintScale, CH_BM_RGB_MUTE,
                     "VOLUME UP/DOWN: NAVIGATE   POWER: SELECT   ESC: EXIT");
  }
}

STATIC VOID ChBmDispatch (IN CH_BM_ITEM *Item)
{
  DEBUG ((DEBUG_INFO, "CHBM: dispatch option %u (action=%d)\n",
          (UINTN)Item->Opt.OptionNumber, (UINTN)Item->Action));
  /* Mu Basecore BootManagerLib 实证（build-uefi run 52107602841 编译门
   * 抓获）：EfiBootManagerBoot 返回 VOID（fire-and-forget，非 classic
   * EDK2 的 EFI_STATUS）。派发后仍在运行 = 未成（boot 失败/动作无暖
   * 重置）→ 调用方按「返回即未成」语义置错误行 + 倒计时重置重试；
   * 已交棒（chainload/动作自暖重置）不返回。 */
  EfiBootManagerBoot (&Item->Opt);
  DEBUG ((DEBUG_INFO, "CHBM: dispatch returned (VOID API)\n"));
}

/* ---------------- 图形主循环 ---------------- */

STATIC VOID ChBmRunText (VOID);   /* fwd：文本回落定义在本文件后部（无 GOP 分支） */

STATIC VOID ChBmRunGraphics (VOID)
{
  CH_GFX_CANVAS C;
  CH_BM_ITEM Items[CH_BM_MAX_OPTIONS];
  EFI_BOOT_MANAGER_LOAD_OPTION *Options = NULL;
  UINTN OptionCount = 0, Count = 0, Selected, DefaultIdx, I;
  UINT16 Timeout;
  INTN Ticks;
  EFI_EVENT TimerEvent = NULL;
  EFI_EVENT Events[2];
  UINTN WaitCount;
  BOOLEAN HaveKeys, KeyFired;
  CHAR8 Info[112];
  CHAR8 Err[64];
  UINT8 Pkt, Gen[CH_COMBINED_GEN_BYTES];
  UINT64 Seq;
  UINTN Slot;
  UINT8 Parsed;
  EFI_STATUS Status;
  EFI_INPUT_KEY Key;

  Err[0] = 0;

  Status = ChGfxInit (&C);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "CHBM: GOP init %r - text fallback\n", Status));
    ChBmRunText ();
    return;
  }
  ChBmCheckpoint (&C, 0xDDEEFFu);

  Status = ChBmCollectOptions (&Options, &OptionCount, Items, &Count);
  if (EFI_ERROR (Status)) {
    Print (L"CH BootMenu: no boot options - BDS default path continues\n");
    gBS->Stall (3000000);
    return;
  }
  DefaultIdx = ChBmAnchorDefault (Items, Count);
  Selected = DefaultIdx;

  Parsed = ChBmReadPreKernelDefault (&Pkt, &Seq, Gen, &Slot);
  if (Parsed == 2) {
    AsciiSPrint (Info, sizeof (Info), "PRE-KERNEL DEFAULT: %s (CHSB2 seq=%llu slot=%a)",
                 Pkt == CH_COMBINED_TARGET_UEFI ? "UEFI/WINDOWS" : "ANDROID",
                 Seq, Slot == 0 ? "boot_a" : "boot_b");
  } else if (Parsed == 1) {
    AsciiSPrint (Info, sizeof (Info), "PRE-KERNEL DEFAULT: %s (CHSB1 seq=%llu slot=%a)",
                 Pkt == CH_COMBINED_TARGET_UEFI ? "UEFI/WINDOWS" : "ANDROID",
                 Seq, Slot == 0 ? "boot_a" : "boot_b");
  } else {
    AsciiSPrint (Info, sizeof (Info), "PRE-KERNEL DEFAULT: UNKNOWN (page invalid/absent)");
  }
  (VOID)Gen; (VOID)Parsed;

  Timeout = PcdGet16 (PcdPlatformBootTimeOut);
  Ticks = (Timeout > 0) ? (INTN)Timeout * 10 : -1;   /* -1 = 无超时 */

  HaveKeys = (gST->ConIn != NULL);
  if (HaveKeys) {
    Status = gBS->CreateEvent (EVT_TIMER, TPL_CALLBACK, NULL, NULL, &TimerEvent);
    if (!EFI_ERROR (Status)) {
      gBS->SetTimer (TimerEvent, TimerPeriodic, 1000000);   /* 100ms 拍 */
    } else {
      TimerEvent = NULL;
    }
  }

  ChBmRender (&C, Items, Count, Selected, DefaultIdx, Ticks, Info, Err);

  for (;;) {
    if (TimerEvent != NULL) {
      if (HaveKeys) {
        Events[0] = gST->ConIn->WaitForKey;
        Events[1] = TimerEvent;
        WaitCount = 2;
      } else {
        Events[0] = TimerEvent;
        WaitCount = 1;
      }
    } else {
      if (!HaveKeys) break;    /* 无键无定时 = 静等（BDS 默认路径兜底） */
      Events[0] = gST->ConIn->WaitForKey;
      WaitCount = 1;
    }
    Status = gBS->WaitForEvent (WaitCount, Events, &I);
    if (EFI_ERROR (Status)) break;

    /* 事件身份判定（不依赖序号假设）：键事件 = ConIn WaitForKey 句柄 */
    KeyFired = (HaveKeys && Events[0] == gST->ConIn->WaitForKey && I == 0);
    if (KeyFired) {
      if (EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key))) continue;
      if (Key.ScanCode == SCAN_UP) {
        Selected = (Selected + Count - 1) % Count;
        Err[0] = 0;
      } else if (Key.ScanCode == SCAN_DOWN) {
        Selected = (Selected + 1) % Count;
        Err[0] = 0;
      } else if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
        ChBmDispatch (&Items[Selected]);
        /* VOID API：派发后仍在运行 = 未成（boot 失败/动作无暖重置）→
         * 错误行 + 倒计时重置重试（与文本回落同 posture）；已交棒
         * （chainload/动作自暖重置）不返回。 */
        AsciiSPrint (Err, sizeof (Err), "BOOT RETURNED - RETRY");
        Ticks = (Timeout > 0) ? (INTN)Timeout * 10 : -1;
      } else if (Key.ScanCode == SCAN_ESC) {
        goto Exit;     /* ESC = 回 BDS 继续默认启动路径 */
      } else {
        continue;
      }
    } else {
      /* 定时器拍（或无键通道的唯一等待源） */
      if (Ticks > 0) --Ticks;
      if (Ticks == 0) {
        ChBmDispatch (&Items[DefaultIdx]);
        /* VOID API：返回 = 默认派发未成 → 错误行 + 重试（对齐图形件
         * 统一「返回即未成」口径；文本回落此分支 = 退出到 BDS）。 */
        AsciiSPrint (Err, sizeof (Err), "DEFAULT BOOT RETURNED");
        Ticks = (Timeout > 0) ? (INTN)Timeout * 10 : -1;
      }
    }
    ChBmRender (&C, Items, Count, Selected, DefaultIdx, Ticks, Info, Err);
  }

Exit:
  if (TimerEvent != NULL) gBS->CloseEvent (TimerEvent);
  if (Options != NULL) EfiBootManagerFreeLoadOptions (Options, OptionCount);
}

/* ---------------- 文本回落（无 GOP） ---------------- */

STATIC VOID ChBmRunText (VOID)
{
  CH_BM_ITEM Items[CH_BM_MAX_OPTIONS];
  EFI_BOOT_MANAGER_LOAD_OPTION *Options = NULL;
  UINTN OptionCount = 0, Count = 0, Selected, DefaultIdx, I;
  UINT16 Timeout;
  INTN Ticks;
  EFI_EVENT TimerEvent = NULL;
  EFI_EVENT Events[2];
  UINTN WaitCount;
  BOOLEAN HaveKeys, KeyFired;
  EFI_INPUT_KEY Key;
  EFI_STATUS Status;

  if (EFI_ERROR (ChBmCollectOptions (&Options, &OptionCount, Items, &Count))) {
    Print (L"CH BootMenu: no boot options - BDS default path continues\n");
    gBS->Stall (3000000);
    return;
  }
  DefaultIdx = ChBmAnchorDefault (Items, Count);
  Selected = DefaultIdx;
  Timeout = PcdGet16 (PcdPlatformBootTimeOut);
  Ticks = (Timeout > 0) ? (INTN)Timeout : -1;

  HaveKeys = (gST->ConIn != NULL);
  if (HaveKeys) {
    Status = gBS->CreateEvent (EVT_TIMER, TPL_CALLBACK, NULL, NULL, &TimerEvent);
    if (!EFI_ERROR (Status)) {
      gBS->SetTimer (TimerEvent, TimerPeriodic, 10000000);   /* 1s 拍 */
    } else {
      TimerEvent = NULL;
    }
  }

  for (;;) {
    Print (L"CH BootMenu (text fallback):\n");
    for (I = 0; I < Count; ++I) {
      Print (L"  %s%2d. %s%s\n", (I == Selected) ? L">" : L" ",
             (UINTN)I, Items[I].Action ? L">> " : L"",
             Items[I].Opt.Description ? Items[I].Opt.Description : L"");
    }
    Print (L"  VOL+ up / VOL- down / POWER select / ESC exit; auto in %d\n",
           (Ticks > 0) ? (INTN)Ticks : 0);

    if (TimerEvent != NULL) {
      if (HaveKeys) {
        Events[0] = gST->ConIn->WaitForKey;
        Events[1] = TimerEvent;
        WaitCount = 2;
      } else {
        Events[0] = TimerEvent;
        WaitCount = 1;
      }
    } else {
      if (!HaveKeys) break;
      Events[0] = gST->ConIn->WaitForKey;
      WaitCount = 1;
    }
    Status = gBS->WaitForEvent (WaitCount, Events, &I);
    if (EFI_ERROR (Status)) break;

    KeyFired = (HaveKeys && Events[0] == gST->ConIn->WaitForKey && I == 0);
    if (KeyFired) {
      if (EFI_ERROR (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key))) continue;
      if (Key.ScanCode == SCAN_UP) {
        Selected = (Selected + Count - 1) % Count;
      } else if (Key.ScanCode == SCAN_DOWN) {
        Selected = (Selected + 1) % Count;
      } else if (Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
        ChBmDispatch (&Items[Selected]);
        Ticks = (Timeout > 0) ? (INTN)Timeout : -1;
      } else if (Key.ScanCode == SCAN_ESC) {
        break;
      } else {
        continue;
      }
    } else if (Ticks > 0 && --Ticks <= 0) {
      ChBmDispatch (&Items[DefaultIdx]);
      break;
    }
  }

  if (TimerEvent != NULL) gBS->CloseEvent (TimerEvent);
  if (Options != NULL) EfiBootManagerFreeLoadOptions (Options, OptionCount);
}

/* ---------------- 入口 ---------------- */

EFI_STATUS
EFIAPI
CaiHongBootMenuEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  (VOID)ImageHandle;
  (VOID)SystemTable;

  DEBUG ((DEBUG_INFO, "CHBM: graphical boot menu entry (CHSB2 reader, PCD-swapped)\n"));
  ChBmRunGraphics ();
  return EFI_SUCCESS;   /* ESC/无选项：回 BDS 继续默认启动路径 */
}
