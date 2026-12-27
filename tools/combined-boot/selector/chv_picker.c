/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— 图形 picker（GUI 批，2026-12-26）。
 * 规格见 chv_picker.h。实现纪律：
 *   - 渲染 = 纯 volatile 写继承 framebuffer（BGRX8888 小端，像素 = B|G<<8|R<<16）；
 *   - FlushFrame = CTR 行长 dc cvac 全屏 + dsb（进任何内核/UEFI 前的硬性要求，
 *     MMU-off 恒等映射下 CPU 写 = PoC 类）；
 *   - 消抖 = 50Hz 采样 2 次稳定（v6 SPMI 配方同族）；初始快照键不选不确认；
   *   - 首帧整屏铺黑避开按钮区（SunUEFI boot-time 工程纪律：首帧绘制不覆盖
   *     按钮内界，控件区由按钮绘制负责）——本实现首帧整屏铺黑后立即画按钮，
   *     等价覆盖；倒计时 1Hz 全行重绘（行更新 380KiB 级，代价可忽略）；
 *   - 无库调用（freestanding），无 64 位非对齐加载（结构体传递避免）。
 */
#include "chv_picker.h"
#include "chv_keys.h"
#include "chv_font.h"

#define BLACK      0x000000u
#define TITLE_RGB  0xF2F4F8u
#define MUTE_RGB   0xC7CCD6u
#define HINT2_RGB  0x9AA1ADu
#define EDGE_SEL   0x4273E2u
#define FILL_SEL   0x14213Du
#define FILL_NORM  0x101216u
#define EDGE_NORM  0x2A2F3Au
#define TEXT_SEL   0x8FB4FFu
#define TEXT_NORM  0xE8ECF2u
#define BAR_BG     0x1A1E26u

#define BTN_X     650u
#define BTN_W     1700u
#define BTN_H     190u
#define BTN_Y(i)  (1120u + 250u * (i))

/* 自制整数平方根（SunUEFI ProductSplash 同形算法）。 */
static uint32_t ChvISqrt(uint32_t n)
{
  uint32_t root = 0, bit = 1u << 30;
  while (bit > n) bit >>= 2;
  while (bit) {
    if (n >= root + bit) { n -= root + bit; root = (root >> 1) + bit; }
    else root >>= 1;
    bit >>= 2;
  }
  return root;
}

static void Fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb)
{
  if (w == 0u || h == 0u) return;
  if (x >= CHV_PICK_FB_WIDTH || y >= CHV_PICK_FB_HEIGHT) return;
  if (w > CHV_PICK_FB_WIDTH - x || h > CHV_PICK_FB_HEIGHT - y) return; /* 越界=编程错误，不画 */
  uint32_t pixel = ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | ((rgb >> 16) & 0xFFu);
  volatile uint32_t *fb = (volatile uint32_t *)(uintptr_t)CHV_PICK_FB_BASE;
  for (uint32_t row = y; row < y + h; ++row) {
    volatile uint32_t *line = fb + (uint32_t)((uint64_t)row * CHV_PICK_FB_WIDTH + x);
    for (uint32_t col = 0; col < w; ++col) line[col] = pixel;
  }
}

#if defined(__aarch64__)
static void FlushFrame(void)
{
  uint64_t sctlr, ctr;
  __asm__ volatile("mrs %0, sctlr_el1\n mrs %1, ctr_el0" : "=r"(sctlr), "=r"(ctr));
  if (sctlr & 1ull) return;             /* MMU on = 非预内核恒等态，不刷 */
  uint64_t line = 4ull << ((ctr >> 16) & 15);
  uint64_t end = CHV_PICK_FB_BASE +
                 (uint64_t)CHV_PICK_FB_WIDTH * CHV_PICK_FB_HEIGHT * 4;
  for (uint64_t a = CHV_PICK_FB_BASE; a < end; a += line)
    __asm__ volatile("dc cvac, %0" :: "r"(a) : "memory");
  __asm__ volatile("dsb sy" ::: "memory");
}

static int CanDraw(void)
{
  uint64_t el, sctlr;
  __asm__ volatile("mrs %0, CurrentEL" : "=r"(el));
  if (el != 4ull) return 0;             /* CurrentEL 读值 = EL<<2：4 = EL1 */
  __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
  if (sctlr & 1ull) return 0;           /* MMU on：非恒等映射态不画 */
  return 1;
}
#else
static void FlushFrame(void) {}
static int CanDraw(void) { return 0; }
#endif

static unsigned TextWidth(const char *s, unsigned scale)
{
  unsigned n = 0;
  while (s[n]) ++n;
  return (n * 6u - 1u) * scale;
}

/* 行主序 5x7 字形，按行提取连续 1 段画矩形（run-length）。 */
static void TextRun(uint32_t x, uint32_t y, unsigned scale, uint32_t rgb, const char *s)
{
  for (unsigned i = 0; s[i]; ++i) {
    const uint8_t *g = ChvFontGlyph((unsigned char)s[i]);
    for (unsigned col = 0; col < 5u; ++col) {
      unsigned row = 0;
      while (row < 7u) {
        if (!(g[row] & (1u << (4u - col)))) { ++row; continue; }
        unsigned first = row;
        while (row < 7u && (g[row] & (1u << (4u - col)))) ++row;
        Fill(x + (i * 6u + col) * scale, y + first * scale, scale,
             (row - first) * scale, rgb);
      }
    }
  }
}

static void TextCenter(uint32_t y, unsigned scale, uint32_t rgb, const char *s)
{
  unsigned w = TextWidth(s, scale);
  if (w > CHV_PICK_FB_WIDTH - 32u) return;
  TextRun((CHV_PICK_FB_WIDTH - w) / 2u, y, scale, rgb, s);
}

/* 品牌区：彩虹弧（6 段同心上半圆弧，自制向量）+ 字标 + 副标。 */
static void DrawBrand(void)
{
  static const uint32_t palette[6] = {
    0xE94B3Cu, 0xF08A24u, 0xF5C518u, 0x3FA34Du, 0x2B7DE9u, 0x7B4FD8u
  };
  for (unsigned i = 0; i < 6u; ++i) {
    int r = 290 - 24 * (int)i;          /* 外红 → 内紫 */
    for (int dy = -r; dy <= 0; ++dy) {
      int dx = (int)ChvISqrt((uint32_t)(r * r - dy * dy));
      Fill((uint32_t)(1500 - dx), (uint32_t)(600 + dy),
           (uint32_t)(2 * dx + 1), 1u, palette[i]);
    }
  }
  TextCenter(700u, 16u, TITLE_RGB, "CAIHONG");
  TextCenter(850u, 6u, MUTE_RGB, "COMBINED BOOT SELECTOR");
}

static void DrawButtons(unsigned selected)
{
  for (unsigned i = 0; i < 2u; ++i) {
    int sel = (selected != 0u) == (i != 0u);
    uint32_t y = BTN_Y(i);
    uint32_t edge = sel ? EDGE_SEL : EDGE_NORM;
    uint32_t fill = sel ? FILL_SEL : FILL_NORM;
    uint32_t text = sel ? TEXT_SEL : TEXT_NORM;
    Fill(BTN_X, y, BTN_W, 4u, edge);
    Fill(BTN_X, y + BTN_H - 4u, BTN_W, 4u, edge);
    Fill(BTN_X, y + 4u, 4u, BTN_H - 8u, edge);
    Fill(BTN_X + BTN_W - 4u, y + 4u, 4u, BTN_H - 8u, edge);
    Fill(BTN_X + 4u, y + 4u, BTN_W - 8u, BTN_H - 8u, fill);
    const char *label = i ? "UEFI" : "ANDROID";
    unsigned lw = TextWidth(label, 13u);
    TextRun(BTN_X + (BTN_W - lw) / 2u, y + 55u, 13u, text, label);
    if (sel) {
      unsigned sw = TextWidth("SELECTED", 8u);
      TextRun(BTN_X + BTN_W - sw - 60u, y + 68u, 8u, EDGE_SEL, "SELECTED");
    }
  }
}

/* 倒计时行：前缀+数字+后缀整行重绘（1Hz）+ 进度条（1700px/3s）。 */
static void DrawCountdownRow(unsigned seconds)
{
  Fill(650u, 1640u, 1700u, 56u, BLACK);
  const char *pre = "AUTO START IN ";
  const char *post = " SECONDS";
  unsigned scale = 8u;
  unsigned w = (23u * 6u - 1u) * scale;
  uint32_t x = (CHV_PICK_FB_WIDTH - w) / 2u;
  TextRun(x, 1640u, scale, MUTE_RGB, pre);
  char digit[2] = {(char)('0' + (seconds % 10u)), 0};
  TextRun(x + 14u * 6u * scale, 1640u, scale, MUTE_RGB, digit);
  TextRun(x + 15u * 6u * scale, 1640u, scale, MUTE_RGB, post);
  Fill(650u, 1730u, 1700u, 8u, BAR_BG);
  if (seconds < 3u) {
    unsigned filled = (3u - seconds) * 1700u / 3u;
    Fill(650u, 1730u, filled, 8u, EDGE_SEL);
  }
}

static void DrawHints(int haveKeys)
{
  Fill(0u, 1790u, CHV_PICK_FB_WIDTH, 150u, BLACK);
  if (haveKeys) {
    TextCenter(1810u, 6u, MUTE_RGB,
               "VOLUME UP ANDROID     VOLUME DOWN UEFI");
    TextCenter(1905u, 5u, HINT2_RGB,
               "POWER CONFIRM     THIS CHOICE IS FOR THIS BOOT ONLY");
  } else {
    TextCenter(1810u, 6u, MUTE_RGB, "CONTINUING SAVED STARTUP");
  }
}

unsigned ChvPickerChoose(unsigned DefaultTarget, int KeysAllowed, uint64_t Freq)
{
  if (!CanDraw()) return DefaultTarget;
  if (Freq < 1000000ull || Freq > 2000000000ull) return DefaultTarget;

  ChvKeys k;
  int haveKeys = KeysAllowed && ChvKeysStart(&k);
  uint8_t stable = 0, candidate = 0, now = 0;
  unsigned samples = 0;
  if (haveKeys && !ChvKeysSample(&k, &stable)) haveKeys = 0;
  candidate = stable;                   /* 初始快照：按住键不选不确认 */

  unsigned selected = DefaultTarget, shown = 3;

  Fill(0u, 0u, CHV_PICK_FB_WIDTH, CHV_PICK_FB_HEIGHT, BLACK);
  DrawBrand();
  TextCenter(980u, 9u, TITLE_RGB, "SELECT STARTUP");
  DrawButtons(selected);
  DrawCountdownRow(3u);
  DrawHints(haveKeys);
  FlushFrame();

  /* 首帧落内存后起计 3 秒（SunUEFI 同纪律）。 */
  uint64_t deadline = ChvCounterTicks() + Freq * 3u;
  uint64_t lastPoll = ChvCounterTicks();
  uint64_t powerTick = 0;
  int powerHeld = 0;

  uint64_t lastNowt = ChvCounterTicks();
  uint32_t sameTicks = 0;
  for (;;) {
    uint64_t nowt = ChvCounterTicks();
    /* CNTVCT 冻结检测：预内核无调度器，deadline 依赖计数器推进；冻结 =
     * 硬件异常 → 回落默认目标（同 Freq 非法分支的安全向纪律；继承 v6
     * WINDOW_ITERS 轮询硬顶纪律的 picker 形态）。 */
    if (nowt == lastNowt) {
      if (++sameTicks > 100000u) { selected = DefaultTarget; break; }
    } else {
      sameTicks = 0;
      lastNowt = nowt;
    }
    if (nowt >= deadline) break;
    unsigned sec = (unsigned)((deadline - nowt + Freq - 1u) / Freq);
    if (sec != shown) { shown = sec; DrawCountdownRow(sec); FlushFrame(); }

    if (haveKeys && nowt - lastPoll >= Freq / 50u) {
      lastPoll = nowt;
      if (!ChvKeysSample(&k, &now)) {
        haveKeys = 0; DrawHints(0); FlushFrame(); continue;
      }
      if (now != candidate) { candidate = now; samples = 1; continue; }
      if (samples < 2) { ++samples; continue; }
      if (stable == now) continue;
      uint8_t pressed = (uint8_t)(now & ~stable);
      uint8_t released = (uint8_t)(stable & ~now);
      /* 和弦保留给 OEM 路径；方向键和弦/电源按住不发射导航（SunUEFI 同纪律） */
      if (!(now & CHV_KEY_POWER) &&
          (now & (CHV_KEY_VOL_UP | CHV_KEY_VOL_DOWN)) !=
              (CHV_KEY_VOL_UP | CHV_KEY_VOL_DOWN)) {
        if (pressed & (CHV_KEY_VOL_UP | CHV_KEY_VOL_DOWN)) {
          unsigned next = (pressed & CHV_KEY_VOL_UP)
                        ? CHV_PICK_TARGET_ANDROID : CHV_PICK_TARGET_UEFI;
          if (next != selected) { selected = next; DrawButtons(selected); }
          DrawCountdownRow(3u);           /* 导航重置倒计时 */
          shown = 3;
          deadline = ChvCounterTicks() + Freq * 3u;
          FlushFrame();
        }
      }
      if (pressed & CHV_KEY_POWER) { powerTick = nowt; powerHeld = 1; }
      if ((released & CHV_KEY_POWER) && powerHeld &&
          nowt - powerTick < Freq &&
          !(now & (CHV_KEY_VOL_UP | CHV_KEY_VOL_DOWN)))
        break;                            /* 短按电源确认 */
      stable = now;
    }
    __asm__ volatile("yield");
  }
  return selected;
}

void ChvPickerFinish(unsigned Selection)
{
  if (!CanDraw()) return;
  /* 擦除控件带（按钮区/倒计时行/提示行），品牌与标题保留 */
  Fill(0u, 1090u, CHV_PICK_FB_WIDTH, 480u, BLACK);
  Fill(0u, 1620u, CHV_PICK_FB_WIDTH, 130u, BLACK);
  Fill(0u, 1790u, CHV_PICK_FB_WIDTH, 180u, BLACK);
  TextCenter(1640u, 8u, MUTE_RGB,
             Selection ? "STARTING UEFI" : "STARTING ANDROID");
  FlushFrame();
}
