/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 平台启动管理库（R3 菜单线，批 #102，2026-12-24；
  BDS splash 增量，GUI 批，2026-12-26）。

  结构参照 SiliciumPkg/Library/BootManagerLib/BootManager.c
  （Mu-Silicium@3aa95a72，BSD-2-Clause-Patent，DuoWoA/Microsoft；同 pin
  源件归档于 caihong-info evidence/84-bds-r1-sources-20261224/
  SiliciumBootManager.c）——BDS 行为逐字保留，增量自写：
    1. BeforeConsole 追加安装 EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL
       （RefreshAllBootOptions 钩子；Silicium 链未安装该协议——
       docs/r1-bds-bootoption-eval.md §3）；
    2. 钩子返回 = 输入深拷贝 + 平台条目（Android / Windows-default
       动作型 FV 薄应用 CaiHongSetDefault，CATEGORY_APP 防误入默认
       启动序列；Linux UKI 文件型，CATEGORY_BOOT + AutoCreate 标记
       介质驱动 stale 自清）；
    3. UnableToBoot 替换：菜单尝试 → 回落 BootOrder 首 ACTIVE BOOT
       项 → 原终态（30s 观察窗 + Shutdown）保留。
    4. 【GUI 批】AfterConsole 末尾追加 ChSplashDraw：stock logo 后画
       caihong 品牌带（白底 + 彩虹弧 + 字标 + 菜单键提示），与 pre-kernel
       选择器 v7 picker / CaiHongBootMenu 应用品牌连续。

  splash 纪律（SunUEFI ProductSplash 契约参照重写）：只用 GOP Blt；
  无 fb 直指针、无分配、无控制台重配、无定时器、无键盘声明、无
  BootLogo2 依赖；失败仅 DEBUG，BDS 继续。渲染原语本文件内联（与
  菜单应用 ChBootMenuGfx 同形双证，gen 脚本断言关键常数一致）；
  字体 = 包共享 Include/ChBootMenuFont.h。不新增库类（#104-#107
  CI 迭代教训：首版不引入新 LibraryClass plumbing）。

  关键语义（源坐标 = pin 树，evidence/84 归档）：
    - 钩子消费：BmBoot.c EfiBootManagerRefreshAllBootOption
      （BmBoot.norm.c L5097-5307）——枚举全体打 AutoCreate 标记
      （L5149-5155）→ LocateProtocol → 钩子返回数组替换输入
      （L5165-5207）→ Nv 调和（stale AutoCreate 删 L5227-5263 /
      新项追加 BootOrder 尾 L5273-5287 / 用户·OS 安装项保护）。
      条目落 Nv 由 BmBoot 调和完成（钩子不直接写 Nv）；钩子多次
      运行（菜单重复打开）经 Nv 去重幂等。
    - 键路径：KeyCallback SCAN_UP → mEnterBootManager → BdsEntry.c
      L1095 PriorityBoot → 菜单（键回调逻辑不 fork，随库自带）。
    - 条目不持久（PcdEmuVariableNvModeEnable=TRUE）→ 每次开机
      BeforeConsole/钩子重注册（与 MsBootOptionsLib 同款幂等）。
    - 默认启动路径不变性：BdsEntry 默认路径不调 RefreshAllBootOption
      （仅菜单 App L1034 / UiApp 调）→ BeforeConsole 注册的
      MsBootPolicy 两条 Windows 条目行为零回归。
**/

#include <Uefi.h>
#include <Library/PcdLib.h>
#include <Library/DebugLib.h>
#include <Library/AcpiTableUpdateLib.h>
#include <Library/DeviceBootManagerLib.h>
#include <Library/PlatformBootManagerLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/SecureBootHandlerLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MsBootOptionsLib.h>
#include <Library/BootGraphicsLib.h>
#include <Library/BootGraphics.h>
#include <Library/PrintLib.h>
#include <Library/DevicePathLib.h>
#include <Library/UefiLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootManagerLib.h>

#include <Protocol/DevicePath.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/PlatformBootManager.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/GraphicsOutput.h>

#include <Configuration/BootDevices.h>

#include "../../Include/CombinedBoot.h"
#include "../../Include/ChBootMenuFont.h"
#include "../../Include/CaiHongAdspPil.h"
#include "CaiHongPlatformBootManager.h"

//
// Global Variables（stock 同形）
//
STATIC UINTN XPos = 0;
STATIC UINTN YPos = 0;

//
// BDS Combo Message（stock 同值；R3 拍板②=首版英文文案）
//
STATIC CONST CHAR8 *ComboMessage = "[Volume Up] Boot Manager";

// BmBoot.c mBmAutoCreateBootOptionGuid 同值（pin 树 BmBoot.c L49；
// 该 GUID 为 BdsDxe 私有，EDK2 惯例本地定义，供 Linux 文件条目
// stale 自清标记使用）。
STATIC CONST EFI_GUID mChAutoCreateBootOptionGuid = {
  0x8108ac4e, 0x9f11, 0x4d59, { 0x85, 0x0e, 0xe2, 0x1a, 0x52, 0x2c, 0x59, 0xb2 }
};

// 薄应用 FV 文件 GUID（与 Applications/CaiHongSetDefault/CaiHongSetDefault.inf
// FILE_GUID 逐字一致；CombinedBoot.h 单一来源）。
STATIC CONST EFI_GUID mChSetDefaultFileGuid = CH_COMBINED_SETDEFAULT_FILE_GUID;

// 钩子前向声明（协议实例静态初始化用）。
STATIC
EFI_STATUS
EFIAPI
ChRefreshAllBootOptions (
  IN  CONST EFI_BOOT_MANAGER_LOAD_OPTION  *BootOptions,
  IN  CONST UINTN                         BootOptionsCount,
  OUT       EFI_BOOT_MANAGER_LOAD_OPTION  **UpdatedBootOptions,
  OUT       UINTN                         *UpdatedBootOptionsCount
  );

// 平台刷新钩子协议实例（BeforeConsole 安装）。
STATIC EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL mChPlatformBootManagerProtocol = {
  EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL_REVISION,
  ChRefreshAllBootOptions
};

/**
  BDS splash 渲染原语（内联自包含，与菜单应用 ChBootMenuGfx 同形双证）。
  颜色 = 0xRRGGBB；全部 ASCII（用户裁定 GUI 不需要中文）。
**/
#define CH_SPL_RGB_BG      0x000000u
#define CH_SPL_RGB_TEXT    0xF2F4F8u
#define CH_SPL_RGB_MUTE    0xC7CCD6u
#define CH_SPL_RGB_HINT    0x9AA1ADu

STATIC CONST UINT32 mChSplashPalette[6] = {
  0xE94B3Cu, 0xF08A24u, 0xF5C518u, 0x3FA34Du, 0x2B7DE9u, 0x7B4FD8u
};

STATIC VOID ChSplashPixel (OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Dst, IN UINT32 Rgb)
{
  Dst->Blue  = (UINT8)(Rgb & 0xFFu);
  Dst->Green = (UINT8)((Rgb >> 8) & 0xFFu);
  Dst->Red   = (UINT8)((Rgb >> 16) & 0xFFu);
  Dst->Reserved = 0;
}

STATIC VOID ChSplashFill (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop,
  IN UINT32 Rgb,
  IN UINT32 X, IN UINT32 Y, IN UINT32 W, IN UINT32 H
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Pixel;
  ChSplashPixel (&Pixel, Rgb);
  Gop->Blt (Gop, &Pixel, EfiBltVideoFill, 0, 0, X, Y, W, H, 0);
}

STATIC UINT32 ChSplashISqrt (UINT32 N)
{
  UINT32 Root = 0, Bit = 1u << 30;
  while (Bit > N) Bit >>= 2;
  while (Bit) {
    if (N >= Root + Bit) { N -= Root + Bit; Root = (Root >> 1) + Bit; }
    else Root >>= 1;
    Bit >>= 2;
  }
  return Root;
}

STATIC UINT32 ChSplashTextWidth (IN CONST CHAR8 *Text, IN UINT32 Scale)
{
  UINT32 N = 0;
  if (Text == NULL || Scale == 0) return 0;
  while (Text[N] != '\0') ++N;
  if (N == 0) return 0;
  return (N * 6u - 1u) * Scale;
}

STATIC VOID ChSplashText (
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop,
  IN UINT32 X, IN UINT32 Y, IN UINT32 Scale, IN UINT32 Rgb,
  IN CONST CHAR8 *Text
  )
{
  UINT32 I, Col, Row, First;
  CONST UINT8 *Glyph;
  CHAR8 Upper;

  if (Text == NULL || Scale == 0) return;
  for (I = 0; Text[I] != '\0'; ++I) {
    Upper = Text[I];
    if (Upper >= 'a' && Upper <= 'z') Upper = (CHAR8)(Upper - 'a' + 'A');
    Glyph = ChFontGlyph ((UINT8)Upper);
    for (Col = 0; Col < 5u; ++Col) {
      Row = 0;
      while (Row < 7u) {
        if (!(Glyph[Row] & (UINT8)(1u << (4u - Col)))) { ++Row; continue; }
        First = Row;
        while (Row < 7u && (Glyph[Row] & (UINT8)(1u << (4u - Col)))) ++Row;
        ChSplashFill (Gop, Rgb, X + (I * 6u + Col) * Scale, Y + First * Scale,
                      Scale, (Row - First) * Scale);
      }
    }
  }
}

/**
  品牌带：黑底 + 彩虹弧（6 段同心上半圆弧，外红→内紫）+ CAIHONG 字标 +
  副标 + 菜单键提示行。与 pre-kernel picker / CaiHongBootMenu 同形自制。
  任何失败 = 静默返回（BDS 继续；stock logo 已在下方画过）。
**/
STATIC VOID ChSplashDraw (VOID)
{
  EFI_STATUS Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;
  UINT32 W, H, Short, Cx, Cy, R0, Band, I;
  UINT32 WordScale, SubScale, HintScale;
  UINT32 WordW, SubW, HintW;
  INT32 Dy, Dx, R;
  CONST CHAR8 *Hint = "VOLUME UP: BOOT MENU   POWER/ENTER: DEFAULT";

  if (gST->ConsoleOutHandle != NULL) {
    Status = gBS->HandleProtocol (gST->ConsoleOutHandle,
                                  &gEfiGraphicsOutputProtocolGuid, (VOID **)&Gop);
    if (EFI_ERROR (Status)) Gop = NULL;
  }
  if (Gop == NULL) {
    Status = gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
    if (EFI_ERROR (Status) || Gop == NULL) return;
  }
  if (Gop->Mode == NULL || Gop->Mode->Info == NULL || Gop->Blt == NULL) return;
  W = Gop->Mode->Info->HorizontalResolution;
  H = Gop->Mode->Info->VerticalResolution;
  if (W < 480 || H < 320 || W > 8192 || H > 8192) return;

  ChSplashFill (Gop, CH_SPL_RGB_BG, 0, 0, W, H);

  Short = (W < H) ? W : H;
  Cx = W / 2u;
  Cy = H * 20u / 100u;
  R0 = Short * 16u / 100u;
  Band = R0 / 8u;
  if (Band < 4u) Band = 4u;
  for (I = 0; I < 6u; ++I) {
    R = (INT32)(R0 - Band * I);
    if (R <= 0) break;
    for (Dy = -R; Dy <= 0; ++Dy) {
      Dx = (INT32)ChSplashISqrt ((UINT32)(R * R - Dy * Dy));
      ChSplashFill (Gop, mChSplashPalette[I], (UINT32)(Cx - Dx), (UINT32)(Cy + Dy),
                    (UINT32)(2 * Dx + 1), 1u);
    }
  }

  WordScale = Short / 120u;
  SubScale = Short / 400u;
  HintScale = Short / 500u;
  if (WordScale < 3u) WordScale = 3u;
  if (SubScale < 1u) SubScale = 1u;
  if (HintScale < 1u) HintScale = 1u;

  WordW = ChSplashTextWidth ("CAIHONG", WordScale);
  ChSplashText (Gop, (W - WordW) / 2u, Cy + R0 / 3u, WordScale, CH_SPL_RGB_TEXT, "CAIHONG");
  SubW = ChSplashTextWidth ("UEFI GRAPHICAL BOOT MENU", SubScale);
  ChSplashText (Gop, (W - SubW) / 2u, Cy + R0 / 3u + WordScale * 9u + Short / 120u,
                SubScale, CH_SPL_RGB_MUTE, "UEFI GRAPHICAL BOOT MENU");
  HintW = ChSplashTextWidth (Hint, HintScale);
  ChSplashText (Gop, (W - HintW) / 2u, H * 90u / 100u, HintScale, CH_SPL_RGB_HINT, Hint);

  DEBUG ((DEBUG_INFO, "CaiHongPlatformBootManager: splash drawn %ux%u\n", W, H));
}

/**
  深拷贝一个加载选项（Description/FilePath/OptionalData 独立分配）。

  协议契约：钩子返回的输出数组由调用方（BmBoot）经
  EfiBootManagerFreeLoadOptions 释放，与输入数组的释放相互独立，
  因此输出项必须深拷贝，不能与输入共享缓冲。
**/
STATIC
EFI_BOOT_MANAGER_LOAD_OPTION *
ChDuplicateLoadOption (
  IN CONST EFI_BOOT_MANAGER_LOAD_OPTION *Option
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION *Copy;

  Copy = AllocateZeroPool (sizeof (*Copy));
  if (Copy == NULL) {
    return NULL;
  }

  Copy->OptionType   = Option->OptionType;
  Copy->Attributes   = Option->Attributes;
  Copy->OptionNumber = Option->OptionNumber;

  if (Option->Description != NULL) {
    Copy->Description = AllocateCopyPool ((StrLen (Option->Description) + 1) * sizeof (CHAR16), Option->Description);
    if (Copy->Description == NULL) {
      goto Fail;
    }
  }
  if (Option->FilePath != NULL) {
    Copy->FilePath = AllocateCopyPool (GetDevicePathSize (Option->FilePath), Option->FilePath);
    if (Copy->FilePath == NULL) {
      goto Fail;
    }
  }
  if (Option->OptionalData != NULL && Option->OptionalDataSize != 0) {
    Copy->OptionalData = AllocateCopyPool (Option->OptionalDataSize, Option->OptionalData);
    if (Copy->OptionalData == NULL) {
      goto Fail;
    }
    Copy->OptionalDataSize = Option->OptionalDataSize;
  }

  return Copy;

Fail:
  if (Copy->Description != NULL) {
    FreePool (Copy->Description);
  }
  if (Copy->FilePath != NULL) {
    FreePool (Copy->FilePath);
  }
  if (Copy->OptionalData != NULL) {
    FreePool (Copy->OptionalData);
  }
  FreePool (Copy);
  return NULL;
}

/**
  构造一个 FV 驻留动作型 Boot#### 条目模板（CATEGORY_APP）。

  OptionalData = 1 字节 ASCII '0'/'1'（=合体 boot 请求页 target）+
  NUL，与 MsBootOptionsLib "SSD"/"USB" 参数先例同款风格；薄应用
  CaiHongSetDefault 启动后自识别 Boot#### 读取之。
  设备路径 = 本镜像所在 FV 卷句柄 + FvFile 节点（CreateFvBootOption
  同款构造，evidence/84 SiliciumMsBootOptionsLib.c L93-167）。
**/
STATIC
EFI_STATUS
ChBuildActionOption (
  OUT EFI_BOOT_MANAGER_LOAD_OPTION *Option,
  IN  CONST CHAR16                 *Description,
  IN  UINT8                        TargetByte
  )
{
  EFI_STATUS                       Status;
  EFI_LOADED_IMAGE_PROTOCOL        *LoadedImage;
  MEDIA_FW_VOL_FILEPATH_DEVICE_PATH FileNode;
  EFI_DEVICE_PATH_PROTOCOL         *DevicePath;
  UINT8                            OptionalData[2];

  // 手工构造 FvFile 节点（自包含；不依赖链上 DevicePathLib 是否
  // 导出 EfiInitializeFwVolDevicepathNode——MsBootOptionsLib 先例
  // 用该辅助，本 fork 用标准节点构造，行为逐字等价）。
  ZeroMem (&FileNode, sizeof (FileNode));
  FileNode.Header.Type    = MEDIA_DEVICE_PATH;
  FileNode.Header.SubType = MEDIA_PIWG_FW_FILE_DP;
  SetDevicePathNodeLength (&FileNode.Header, sizeof (FileNode));
  CopyGuid (&FileNode.FvFileName, &mChSetDefaultFileGuid);

  Status = gBS->HandleProtocol (
                  gImageHandle,
                  &gEfiLoadedImageProtocolGuid,
                  (VOID **)&LoadedImage
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DevicePath = AppendDevicePathNode (
                 DevicePathFromHandle (LoadedImage->DeviceHandle),
                 (EFI_DEVICE_PATH_PROTOCOL *)&FileNode
                 );
  if (DevicePath == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  OptionalData[0] = TargetByte;
  OptionalData[1] = 0;   // NUL（ASCII 串先例）

  Status = EfiBootManagerInitializeLoadOption (
             Option,
             LoadOptionNumberUnassigned,
             LoadOptionTypeBoot,
             LOAD_OPTION_CATEGORY_APP | LOAD_OPTION_ACTIVE,
             (CHAR16 *)Description,
             DevicePath,
             OptionalData,
             sizeof (OptionalData)
             );

  FreePool (DevicePath);
  return Status;
}

/**
  追加一个动作条目到钩子输出数组（对累计数组幂等去重）。
  缓冲所有权移交输出数组（调用方经 EfiBootManagerFreeLoadOptions 释放）。
**/
STATIC
EFI_STATUS
ChAppendActionOption (
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION *Updated,
  IN OUT UINTN                        *Count,
  IN     UINTN                        Capacity,
  IN     CONST CHAR16                 *Description,
  IN     UINT8                        TargetByte
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION Candidate;
  EFI_STATUS                   Status;
  INTN                         Index;

  if (*Count >= Capacity) {
    return EFI_OUT_OF_RESOURCES;
  }

  ZeroMem (&Candidate, sizeof (Candidate));
  Status = ChBuildActionOption (&Candidate, Description, TargetByte);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: build action option %r\n", Status));
    return Status;
  }

  // 对累计数组去重（防同一会话内重复追加）
  Index = EfiBootManagerFindLoadOption (&Candidate, Updated, *Count);
  if (Index != -1) {
    EfiBootManagerFreeLoadOption (&Candidate);
    return EFI_SUCCESS;
  }

  Updated[*Count] = Candidate;
  (*Count)++;
  return EFI_SUCCESS;
}

/**
  Linux UKI 文件条目：ESP \EFI\Linux\UKI（EFI stub），回落
  \EFI\BOOT\BOOTAA64.EFI（短路径回落语义，R1 评估 §11）。
  OptionalData 带 AutoCreate 标记 → 介质拔出后经 BmBoot 调和自动
  删除（stale 自清）。介质缺席（当前 ESP 现状）→ 不注册，跳过。
**/
STATIC
VOID
ChAppendLinuxFileOption (
  IN OUT EFI_BOOT_MANAGER_LOAD_OPTION *Updated,
  IN OUT UINTN                        *Count,
  IN     UINTN                        Capacity
  )
{
  EFI_HANDLE                   *Handles = NULL;
  UINTN                        HandleCount = 0;
  UINTN                        Index;
  EFI_STATUS                   Status;
  EFI_BOOT_MANAGER_LOAD_OPTION Candidate;

  if (*Count >= Capacity) {
    return;
  }

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiSimpleFileSystemProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
    EFI_FILE_PROTOCOL               *Root = NULL;
    EFI_FILE_PROTOCOL               *File = NULL;
    CONST CHAR16                    *FileName = NULL;
    EFI_DEVICE_PATH_PROTOCOL        *FileDp;

    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEfiSimpleFileSystemProtocolGuid,
                    (VOID **)&Fs
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }
    if (EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
      continue;
    }

    // UKI 优先，BOOTAA64.EFI 回落
    if (!EFI_ERROR (Root->Open (Root, &File, L"\\EFI\\Linux\\UKI", EFI_FILE_MODE_READ, 0))) {
      FileName = L"\\EFI\\Linux\\UKI";
    } else if (!EFI_ERROR (Root->Open (Root, &File, L"\\EFI\\BOOT\\BOOTAA64.EFI", EFI_FILE_MODE_READ, 0))) {
      FileName = L"\\EFI\\BOOT\\BOOTAA64.EFI";
    }

    if (FileName != NULL) {
      File->Close (File);
      FileDp = FileDevicePath (DevicePathFromHandle (Handles[Index]), (CHAR16 *)FileName);
      if (FileDp != NULL) {
        ZeroMem (&Candidate, sizeof (Candidate));
        Status = EfiBootManagerInitializeLoadOption (
                   &Candidate,
                   LoadOptionNumberUnassigned,
                   LoadOptionTypeBoot,
                   LOAD_OPTION_CATEGORY_BOOT | LOAD_OPTION_ACTIVE,
                   (CHAR16 *)L"Linux (UKI)",
                   FileDp,
                   (UINT8 *)&mChAutoCreateBootOptionGuid,
                   sizeof (EFI_GUID)
                   );
        FreePool (FileDp);
        if (!EFI_ERROR (Status)) {
          if (EfiBootManagerFindLoadOption (&Candidate, Updated, *Count) == -1) {
            Updated[*Count] = Candidate;
            (*Count)++;
          } else {
            EfiBootManagerFreeLoadOption (&Candidate);
          }
        }
      }
      Root->Close (Root);
      break;   // 首卷命中即止（通常单 ESP；多卷简化为首版行为）
    }

    Root->Close (Root);
  }

  FreePool (Handles);
}

/**
  平台刷新钩子（EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL 契约，
  evidence/84 MuPlatformBootManagerProtocol.h 逐字签名）。

  输出 = 输入深拷贝（保留 BmBoot 打的 AutoCreate 标记与介质语义）
  + 平台条目追加（动作×2 + UKI×1）。任一分配失败 →
  EFI_OUT_OF_RESOURCES，BDS 退回无平台项路径（菜单仍可用）。
**/
STATIC
EFI_STATUS
EFIAPI
ChRefreshAllBootOptions (
  IN  CONST EFI_BOOT_MANAGER_LOAD_OPTION  *BootOptions,
  IN  CONST UINTN                         BootOptionsCount,
  OUT       EFI_BOOT_MANAGER_LOAD_OPTION  **UpdatedBootOptions,
  OUT       UINTN                         *UpdatedBootOptionsCount
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION *Updated;
  EFI_BOOT_MANAGER_LOAD_OPTION *Dup;
  UINTN                        Capacity;
  UINTN                        Count;
  UINTN                        Index;
  EFI_STATUS                   Status;

  if (UpdatedBootOptions == NULL || UpdatedBootOptionsCount == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  *UpdatedBootOptions      = NULL;
  *UpdatedBootOptionsCount = 0;

  Capacity = BootOptionsCount + 3;   // 动作×2 + UKI×1
  Updated = AllocateZeroPool (Capacity * sizeof (*Updated));
  if (Updated == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  // 1) 原样深拷贝输入（保留 AutoCreate 标记）
  Count = 0;
  for (Index = 0; Index < BootOptionsCount; Index++) {
    Dup = ChDuplicateLoadOption (&BootOptions[Index]);
    if (Dup == NULL) {
      goto Fail;
    }
    Updated[Count++] = *Dup;
    FreePool (Dup);
  }

  // 2) 动作条目（FV 薄应用，CATEGORY_APP——BootBootOptions L409-411
  //    跳过非 BOOT 类，永不误入默认自动启动序列）
  Status = ChAppendActionOption (Updated, &Count, Capacity,
             L"Android (set default & reboot)", (UINT8)'0');
  if (EFI_ERROR (Status)) {
    goto Fail;
  }
  Status = ChAppendActionOption (Updated, &Count, Capacity,
             L"Windows (set default & reboot)", (UINT8)'1');
  if (EFI_ERROR (Status)) {
    goto Fail;
  }

  // 3) Linux UKI 文件条目（介质在才注册；AutoCreate 标记 stale 自清）
  ChAppendLinuxFileOption (Updated, &Count, Capacity);

  *UpdatedBootOptions      = Updated;
  *UpdatedBootOptionsCount = Count;
  return EFI_SUCCESS;

Fail:
  for (Index = 0; Index < Count; Index++) {
    EfiBootManagerFreeLoadOption (&Updated[Index]);
  }
  FreePool (Updated);
  return EFI_OUT_OF_RESOURCES;
}

/**
  BDS 入口前（stock 行为逐字保留 + 钩子安装增量）。
**/
VOID
EFIAPI
PlatformBootManagerBeforeConsole ()
{
  EFI_STATUS Status;
  EFI_HANDLE Handle = NULL;

  //
  // stock 行为（Silicium BootManager.c L37-57）
  //
  EfiEventGroupSignal (&gEfiEndOfDxeEventGroupGuid);
  EfiBootManagerDispatchDeferredImages ();
  MsBootOptionsLibRegisterDefaultBootOptions ();
  EfiBootManagerUpdateConsoleVariable (ConIn,  (EFI_DEVICE_PATH_PROTOCOL *)&KeypadDevicePath, NULL);
  EfiBootManagerUpdateConsoleVariable (ConOut, (EFI_DEVICE_PATH_PROTOCOL *)&DisplayDevicePath, NULL);
  EfiBootManagerUpdateConsoleVariable (ErrOut, (EFI_DEVICE_PATH_PROTOCOL *)&DisplayDevicePath, NULL);
  DeviceBootManagerBeforeConsole (NULL, NULL);

  //
  // R3 增量：安装平台刷新钩子（早于任何 RefreshAllBootOption 调用方——
  // 菜单 App L1034 / UiApp；默认启动路径不调钩子，零回归）。
  //
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEdkiiPlatformBootManagerProtocolGuid,
                  (VOID *)&mChPlatformBootManagerProtocol,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: install RefreshAllBootOptions hook %r\n", Status));
  }
}

/**
  GOP 后置（stock 逐字保留）。
**/
VOID
PostGopSetup (
  OUT EFI_GRAPHICS_OUTPUT_PROTOCOL **GopProtocol
  )
{
  EFI_STATUS                    Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *LocalGopProtocol;

  if (GopProtocol == NULL) {
    return;
  }

  Status = gBS->HandleProtocol (gST->ConsoleOutHandle, &gEfiGraphicsOutputProtocolGuid, (VOID *)&LocalGopProtocol);
  if (EFI_ERROR (Status) && Status != EFI_UNSUPPORTED) {
    DEBUG ((EFI_D_ERROR, "%a: Failed to Locate GOP Protocol from Handle! Status = %r\n", __FUNCTION__, Status));
    return;
  }

  if (Status == EFI_UNSUPPORTED) {
    Status = gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID *)&LocalGopProtocol);
    if (EFI_ERROR (Status)) {
      DEBUG ((EFI_D_ERROR, "%a: Failed to Locate GOP Protocol! Status = %r\n", __FUNCTION__, Status));
      return;
    }
    Status = gBS->InstallProtocolInterface (&gST->ConsoleOutHandle, &gEfiGraphicsOutputProtocolGuid, EFI_NATIVE_INTERFACE, LocalGopProtocol);
    if (EFI_ERROR (Status)) {
      DEBUG ((EFI_D_ERROR, "%a: Failed to Install GOP Protocol onto \"ConsoleOutHandle\"! Status = %r\n", __FUNCTION__, Status));
    }
  }

  *GopProtocol = LocalGopProtocol;
}

/**
  控制台后（stock 逐字保留：logo + 键回调注册 + 组合消息位置）。
**/
VOID
EFIAPI
PlatformBootManagerAfterConsole ()
{
  EFI_STATUS                    Status      = EFI_SUCCESS;
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *GopProtocol = NULL;

  PostGopSetup (&GopProtocol);

  Status = DisplayBootGraphic (BG_SYSTEM_LOGO);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: Failed to Display Boot Logo! Status = %r\n", __FUNCTION__, Status));
  }

  Status = RegisterKeyCallback ((EFI_DEVICE_PATH_PROTOCOL *)&KeypadDevicePath);
  if (!EFI_ERROR (Status) && GopProtocol != NULL) {
    UINT32 ScreenWidth  = GopProtocol->Mode->Info->HorizontalResolution;
    UINT32 ScreenHeight = GopProtocol->Mode->Info->VerticalResolution;

    XPos = (ScreenWidth - AsciiStrLen (ComboMessage) * EFI_GLYPH_WIDTH) / 2;
    YPos = ScreenHeight * 48 / 50;
  }

  DeviceBootManagerAfterConsole ();

  //
  // GUI 批增量：stock logo 后画 caihong 品牌带（与 pre-kernel picker /
  // CaiHongBootMenu 品牌连续）。失败仅 DEBUG，BDS 继续。
  //
  ChSplashDraw ();

  {
    CAIHONG_ADSP_PIL_PROTOCOL  *AdspPil;
    EFI_STATUS                 AdspStatus;

    AdspStatus = gBS->LocateProtocol (
                       &gCaiHongAdspPilProtocolGuid,
                       NULL,
                       (VOID **)&AdspPil
                       );
    if (!EFI_ERROR (AdspStatus) && (AdspPil != NULL) && (AdspPil->Start != NULL)) {
      DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: app-level ADSP PIL begin\n"));
      AdspStatus = AdspPil->Start ();
      DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: app-level ADSP PIL=%r\n", AdspStatus));
    } else {
      DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: ADSP PIL protocol %r\n", AdspStatus));
    }
  }
}

/**
  on-demand ConIn（stock 透传）。
**/
VOID
EFIAPI
PlatformBootManagerOnDemandConInConnect ()
{
  DeviceBootManagerOnDemandConInConnect ();
}

/**
  启动完成记录（stock no-op）。
**/
VOID
EFIAPI
PlatformBootManagerProcessBootCompletion (
  OUT EFI_BOOT_MANAGER_LOAD_OPTION *BootOption
  )
{
  (VOID)BootOption;
  return;
}

/**
  硬键启动（stock 逐字保留：音量上 → 菜单）。
  GUI 批注：菜单应用经 PcdBootManagerMenuFile 交换为 CaiHongBootMenu
  （图形），本路径（MsBootOptionsLibGetBootManagerMenu 消费 PCD）自动
  重定向，无需改库。
**/
VOID
EFIAPI
PlatformBootManagerPriorityBoot (
  IN OUT UINT16 **BootNext
  )
{
  EFI_STATUS                   Status;
  EFI_BOOT_MANAGER_LOAD_OPTION LoadOption;
  BOOLEAN                      BootManagerFlag;

  UnregisterKeyCallback ();

  BootManagerFlag = EnterBootManager ();
  if (BootManagerFlag == FALSE) {
    return;
  }

  Status = MsBootOptionsLibGetBootManagerMenu (&LoadOption, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: Failed to get Boot Manager Load Option! Status = %r", __FUNCTION__, Status));
    return;
  }

  EfiBootManagerBoot (&LoadOption);
  EfiBootManagerFreeLoadOption (&LoadOption);
  (VOID)BootNext;
}

/**
  等待回调（stock 逐字保留：组合消息两帧进度点）。
**/
VOID
EFIAPI
PlatformBootManagerWaitCallback (
  IN UINT16 TimeoutRemain
  )
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Color;

  if (XPos == 0 && YPos == 0) {
    return;
  }

  UINT16 Timeout = PcdGet16 (PcdPlatformBootTimeOut);

  if (TimeoutRemain == Timeout || TimeoutRemain == 0) {
    UINT8 DrawColor = (TimeoutRemain == Timeout) ? 0xFF : 0x00;

    Color.Red = Color.Green = Color.Blue = DrawColor;
    AsciiPrintXY (XPos, YPos, &Color, NULL, ComboMessage);
  }
}

/**
  无法启动（R3 替换点；stock = logo + Print + 10s Stall + Shutdown，
  evidence/84 SiliciumBootManager.c L200-224）。

  替换语义（设计稿 §2.2）：
    1) 提示 + 原 stock logo（视觉连续）；
    2) 尝试启动菜单（用户可手动选条目；ESC 退出返回）——GUI 批后
       菜单 = CaiHongBootMenu 图形应用（PCD 交换自动重定向）；
    3) 回落 BootOrder 首项 ACTIVE BOOT 类（动作 APP 项跳过——
       CATEGORY_APP 显式过滤；菜单项不入 Nv——
       PcdBootManagerInBootOrder=FALSE 时 BmBoot L5527-5531 不写
       Boot####，GetLoadOptions 不列出，天然免疫）；
    4) 终态保留 stock 族（30s 观察窗供拍照取证 → Shutdown；
       原 10s → 30s 为 Invoker 同设备模式）。
**/
VOID
EFIAPI
PlatformBootManagerUnableToBoot ()
{
  EFI_STATUS                   Status;
  EFI_BOOT_MANAGER_LOAD_OPTION MenuOption;
  EFI_BOOT_MANAGER_LOAD_OPTION *Options;
  UINTN                        OptionCount = 0;
  UINTN                        Index;
  BOOLEAN                      Booted = FALSE;

  DeviceBootManagerUnableToBoot ();

  Status = DisplayBootGraphic (BG_NO_BOOT_OS);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: Failed to Display No Boot OS Logo! Status = %r\n", __FUNCTION__, Status));
  }
  Print (L"No Operating System Found! Opening boot manager...\n");

  // 2) 菜单尝试
  Status = MsBootOptionsLibGetBootManagerMenu (&MenuOption, NULL);
  if (!EFI_ERROR (Status)) {
    EfiBootManagerBoot (&MenuOption);
    EfiBootManagerFreeLoadOption (&MenuOption);
  } else {
    DEBUG ((DEBUG_ERROR, "CaiHongPlatformBootManager: get boot manager menu %r\n", Status));
  }

  // 3) 回落 BootOrder 首项 ACTIVE BOOT 类
  Options = EfiBootManagerGetLoadOptions (&OptionCount, LoadOptionTypeBoot);
  if (Options != NULL) {
    for (Index = 0; Index < OptionCount; Index++) {
      if ((Options[Index].Attributes & LOAD_OPTION_ACTIVE) == 0) {
        continue;
      }
      if ((Options[Index].Attributes & LOAD_OPTION_CATEGORY) != LOAD_OPTION_CATEGORY_BOOT) {
        continue;
      }
      EfiBootManagerBoot (&Options[Index]);
      Booted = TRUE;
      break;
    }
    EfiBootManagerFreeLoadOptions (Options, OptionCount);
  }
  if (Booted) {
    return;
  }

  // 4) 终态（stock 族保留；观察窗 10s→30s 供拍照取证）
  Print (L"No Operating System Found! Please make sure that an OS is Installed.\n");
  gBS->Stall (30000000);
  gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
  CpuDeadLoop ();
}

/**
  BDS 入口（stock 逐字保留）。
**/
VOID
EFIAPI
PlatformBootManagerBdsEntry ()
{
  EFI_STATUS Status;

  Status = SetupSecureBoot ();
  ASSERT_EFI_ERROR (Status);

  UpdateAcpiTables ();

  DeviceBootManagerBdsEntry ();
}
