/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 图形菜单 GOP 渲染原语实现（GUI 批，2026-12-26）。
  规格与契约见 ChBootMenuGfx.h。渲染 = GOP Blt VideoFill 行/run 矩形；
  颜色 = 0xRRGGBB（品牌 palette 与 pre-kernel picker 同族，自制）。
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/GraphicsOutput.h>

#include "../../Include/ChBootMenuFont.h"
#include "ChBootMenuGfx.h"

#define CH_GFX_RGB_TEXT   0x383D46u
#define CH_GFX_RGB_MUTE   0x656B75u

STATIC VOID ChGfxPixelFromRgb (OUT EFI_GRAPHICS_OUTPUT_BLT_PIXEL *Dst, IN UINT32 Rgb)
{
  Dst->Blue  = (UINT8)(Rgb & 0xFFu);
  Dst->Green = (UINT8)((Rgb >> 8) & 0xFFu);
  Dst->Red   = (UINT8)((Rgb >> 16) & 0xFFu);
  Dst->Reserved = 0;
}

EFI_STATUS ChGfxInit (OUT CH_GFX_CANVAS *Canvas)
{
  EFI_STATUS Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop = NULL;

  if (Canvas == NULL) return EFI_INVALID_PARAMETER;
  ZeroMem (Canvas, sizeof (*Canvas));

  if (gST->ConsoleOutHandle != NULL) {
    Status = gBS->HandleProtocol (gST->ConsoleOutHandle,
                                  &gEfiGraphicsOutputProtocolGuid, (VOID **)&Gop);
    if (EFI_ERROR (Status)) Gop = NULL;
  }
  if (Gop == NULL) {
    Status = gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
    if (EFI_ERROR (Status) || Gop == NULL) return EFI_UNSUPPORTED;
  }
  if (Gop->Mode == NULL || Gop->Mode->Info == NULL) return EFI_UNSUPPORTED;

  Canvas->Gop = Gop;
  Canvas->W = Gop->Mode->Info->HorizontalResolution;
  Canvas->H = Gop->Mode->Info->VerticalResolution;
  if (Canvas->W < CH_GFX_FB_MIN_W || Canvas->H < CH_GFX_FB_MIN_H ||
      Canvas->W > CH_GFX_FB_MAX_W || Canvas->H > CH_GFX_FB_MAX_H) {
    return EFI_UNSUPPORTED;
  }
  return EFI_SUCCESS;
}

VOID ChGfxFill (IN CH_GFX_CANVAS *Canvas, IN UINT32 X, IN UINT32 Y,
                IN UINT32 W, IN UINT32 H, IN UINT32 Rgb)
{
  EFI_GRAPHICS_OUTPUT_BLT_PIXEL Pixel;
  EFI_STATUS Status;

  if (Canvas == NULL || Canvas->Gop == NULL || W == 0 || H == 0) return;
  if (X >= Canvas->W || Y >= Canvas->H) return;
  if (W > Canvas->W - X || H > Canvas->H - Y) return;   /* 越界不画（安全向） */

  ChGfxPixelFromRgb (&Pixel, Rgb);
  Status = Canvas->Gop->Blt (Canvas->Gop, &Pixel, EfiBltVideoFill, 0, 0,
                             X, Y, W, H, 0);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "CHBM: blt fill(%u,%u,%u,%u) %r\n", X, Y, W, H, Status));
  }
}

UINT32 ChGfxTextWidth (IN CONST CHAR8 *Text, IN UINT32 Scale)
{
  UINT32 N = 0;
  if (Text == NULL || Scale == 0) return 0;
  while (Text[N] != '\0') ++N;
  if (N == 0) return 0;
  return (N * 6u - 1u) * Scale;
}

VOID ChGfxText (IN CH_GFX_CANVAS *Canvas, IN UINT32 X, IN UINT32 Y,
                IN UINT32 Scale, IN UINT32 Rgb, IN CONST CHAR8 *Text)
{
  UINT32 I, Col, Row, First;
  CONST UINT8 *Glyph;
  CHAR8 Upper;

  if (Canvas == NULL || Text == NULL || Scale == 0) return;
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
        ChGfxFill (Canvas, X + (I * 6u + Col) * Scale, Y + First * Scale,
                   Scale, (Row - First) * Scale, Rgb);
      }
    }
  }
}

VOID ChGfxTextCenter (IN CH_GFX_CANVAS *Canvas, IN UINT32 Y, IN UINT32 Scale,
                      IN UINT32 Rgb, IN CONST CHAR8 *Text)
{
  UINT32 W;
  if (Canvas == NULL || Text == NULL) return;
  W = ChGfxTextWidth (Text, Scale);
  if (W == 0 || W > Canvas->W - 32u) return;
  ChGfxText (Canvas, (Canvas->W - W) / 2u, Y, Scale, Rgb, Text);
}

/* 自制整数平方根（与 pre-kernel picker 同形）。 */
STATIC UINT32 ChGfxISqrt (UINT32 N)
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

VOID ChGfxBrand (IN CH_GFX_CANVAS *Canvas)
{
  /* 彩虹弧：6 段同心上半圆弧（外红→内紫），圆心 (W/2, H*20/100)，
   * 半径按短边自适应（16% 起，带厚 R0/8），与 pre-kernel picker 同形
   * 但比例化（菜单顶部品牌区更紧凑）。 */
  static const UINT32 Palette[6] = {
    0xE94B3Cu, 0xF08A24u, 0xF5C518u, 0x3FA34Du, 0x2B7DE9u, 0x7B4FD8u
  };
  UINT32 Short, R0, Band, I, Cx, Cy;
  INT32 Dy, Dx, R;

  if (Canvas == NULL) return;
  Short = (Canvas->W < Canvas->H) ? Canvas->W : Canvas->H;
  Cx = Canvas->W / 2u;
  Cy = Canvas->H * 20u / 100u;
  R0 = Short * 16u / 100u;                /* 最外带半径 */
  Band = R0 / 8u;                         /* 带厚（6 带） */
  if (Band < 4u) Band = 4u;

  for (I = 0; I < 6u; ++I) {
    R = (INT32)(R0 - Band * I);
    if (R <= 0) break;
    for (Dy = -R; Dy <= 0; ++Dy) {
      Dx = (INT32)ChGfxISqrt ((UINT32)(R * R - Dy * Dy));
      ChGfxFill (Canvas, (UINT32)(Cx - Dx), (UINT32)(Cy + Dy),
                 (UINT32)(2 * Dx + 1), 1u, Palette[I]);
    }
  }

  /* 字标 + 副标（scale 按短边自适应） */
  {
    UINT32 WordScale = Short / 120u;
    UINT32 SubScale = Short / 400u;
    if (WordScale < 3u) WordScale = 3u;
    if (SubScale < 1u) SubScale = 1u;
    ChGfxTextCenter (Canvas, Cy + R0 / 3u, WordScale, CH_GFX_RGB_TEXT, "CAIHONG");
    ChGfxTextCenter (Canvas, Cy + R0 / 3u + WordScale * 9u + Short / 120u,
                     SubScale, CH_GFX_RGB_MUTE, "UEFI GRAPHICAL BOOT MENU");
  }
}
