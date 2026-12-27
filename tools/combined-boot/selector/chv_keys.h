/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— SPMI observer 键读取（GUI 批，2026-12-26）。
 *
 * 从 v6（仓库 f1199f3）bootselect.c 原样提取的已活体验证配方（零行为变更）：
 *   ARB_CORE 0x0C400000 / ARB_CFG 0x0C42D000 / ARB_OBS 0x0C440000；
 *   APID 搜 (CORE+0x2000+4*I>>8)&0xFFF==PPID 且 CFG+4*I owner==0；
 *   observer 通道一字节 EXT_READL：OBS+0x20*A 写命令 (1<<27)|((addr&0xFF)<<4)，
 *   +8 bit0 done / bits1-3 error，数据 +0x18；
 *   PMK8550 PON 0x013 RT_STS 0x1310：bit7 KPDPWR（电源）/ bit6 RESIN（音量上）；
 *   PM8550 GPIO6 0x18D RT_STS 0x8D10：bit0 低有效（音量下）。
 *   ⚠ 本机映射与 SunUEFI piano 相反（他们 RESIN=音量下/GPIO6=音量上）——
 *     设备相关常量禁抄，以本机活体验证 + CaiHongSpmiKeys 驱动实例 +
 *     docs/input-device-analysis.md 极性表为准（DESIGN-GUI §6 三证表）。
 * 零 PMIC 写。GPL（SunUEFI EarlyKeys）不搬码——本实现 = v6 自研配方的模块提取。
 */
#ifndef CHV_KEYS_H
#define CHV_KEYS_H

#include <stdint.h>

#define CHV_KEY_POWER   0x01u   /* PON  bit7 KPDPWR   */
#define CHV_KEY_VOL_UP  0x02u   /* PON  bit6 RESIN    */
#define CHV_KEY_VOL_DOWN 0x04u  /* GPIO6 bit0 低有效 */

typedef struct {
  uint16_t PonApid, GpioApid;
  int Ok;
} ChvKeys;

/* PPID 发现（ARB v7 version 0x7xxxxxxx，APID 数 ≤1024）。失败 Ok=0。 */
int ChvKeysStart(ChvKeys *k);

/* 采样一拍（bit0/1/2 = power/vol-up/vol-down）。失败返回 0（调用方降级）。 */
int ChvKeysSample(ChvKeys *k, uint8_t *pressed);

/* v6 对称翻转逃逸窗（~3s）：按住音量下或电源 ≥150ms = 返回该键位；
 * 无按键/异常/超窗 = 0。音量上刻意不算逃逸（保留给图形导航）。
 * 融合批 #150：实现 = v11 hand-asm naked 窗体逐字移植（chv_keys.c，块内
 * 零 bl，形态确定性免疫编译器漂移）；本头注口径不变。 */
uint32_t ChvKeysEscapeWindow(void);

/* CNTFRQ_EL0 / CNTVCT_EL0（freestanding 计数源；调用方做范围守卫）。 */
uint64_t ChvCounterFreq(void);
uint64_t ChvCounterTicks(void);

#endif /* CHV_KEYS_H */
