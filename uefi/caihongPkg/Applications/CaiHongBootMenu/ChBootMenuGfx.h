/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 图形菜单 GOP 渲染原语（GUI 批，2026-12-26）。

  契约（SunUEFI ProductSplash 同纪律参照重写）：
    - 只用真 GOP Blt 接口（EfiBltVideoFill）；无 fb 直指针、无分配、
      无控制台重配、无定时器、无键盘声明、无 BootLogo2 依赖；
    - 分辨率自适应（480..8192 守卫类），调用方负责模式已就绪；
    - 全部 ASCII（用户裁定：GUI 不需要中文）；字体 = ../../Include/
      ChBootMenuFont.h 自制 5x7（与 pre-kernel 选择器 chv_font.h 逐字
      同表，gen 脚本断言，防漂移）。
**/

#ifndef _CH_BOOT_MENU_GFX_H_
#define _CH_BOOT_MENU_GFX_H_

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>

#define CH_GFX_FB_MIN_W   480u
#define CH_GFX_FB_MIN_H   320u
#define CH_GFX_FB_MAX_W   8192u
#define CH_GFX_FB_MAX_H   8192u

typedef struct {
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop;
  UINT32 W;
  UINT32 H;
} CH_GFX_CANVAS;

/**
  定位 GOP（ConsoleOutHandle 优先，LocateProtocol 兜底，PostGopSetup 同款）。
  失败返回错误码（调用方文本回落）。
**/
EFI_STATUS ChGfxInit (OUT CH_GFX_CANVAS *Canvas);

/** 矩形填充（越界调用 = 编程错误，直接不画，安全向）。 */
VOID ChGfxFill (IN CH_GFX_CANVAS *Canvas, IN UINT32 X, IN UINT32 Y,
                IN UINT32 W, IN UINT32 H, IN UINT32 Rgb);

/** 5x7 行主序文本（scale 缩放；未知字符 = 空格）。 */
VOID ChGfxText (IN CH_GFX_CANVAS *Canvas, IN UINT32 X, IN UINT32 Y,
                IN UINT32 Scale, IN UINT32 Rgb, IN CONST CHAR8 *Text);

UINT32 ChGfxTextWidth (IN CONST CHAR8 *Text, IN UINT32 Scale);

/** 水平居中文本（超出宽度守卫不画）。 */
VOID ChGfxTextCenter (IN CH_GFX_CANVAS *Canvas, IN UINT32 Y, IN UINT32 Scale,
                      IN UINT32 Rgb, IN CONST CHAR8 *Text);

/** 品牌区（彩虹弧 + CAIHONG 字标 + 副标；pre-kernel picker 同形自制）。 */
VOID ChGfxBrand (IN CH_GFX_CANVAS *Canvas);

#endif
