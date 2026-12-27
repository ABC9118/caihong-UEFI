/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— 图形 picker（GUI 批，2026-12-26）。
 *
 * 在 ABL 继承的帧缓冲（splash_region，walker 已逐字证明）上画 3 秒选择页：
 *   品牌（彩虹弧+字标+副标）/ 标题 / 双按钮 ANDROID·UEFI / 倒计时进度条 /
 *   按键提示行；音量上=ANDROID、音量下=UEFI、短按电源（1s 内松开且无方向
 *   键按住）=确认；方向键导航重置倒计时；初始按住键不选不确认；和弦不发射；
 *   按键读取失败走默认；**选择只影响本次启动，不写请求页**（持久化唯一通道
 *   = CHSB2 写者三件：packer/bootswitch/CaiHongSetDefault）。
 *
 * 运行态纪律（调用方保证）：EL1、MMU off（恒等映射）、DAIF 全掩、VBAR 武装、
 * 私有栈已立。本模块只画继承 framebuffer——零时钟/GPIO/额外 MMIO（SunUEFI
 * EarlySplash 同纪律）；任何解析/计数失败 = 调用方回落 v6 键行为。
 *
 * 常量按本机三证重导（DESIGN-GUI §6）：0xD5100000/0x2B00000/3000x2120
 * （acpi/resource-map.csv L446 + run#21 GOP + verification-matrix V-DISP-2）；SunUEFI piano
 * = 0xFC800000/3200x2136，设备相关禁抄。
 *
 * SPDX 与上游无关，本工程原创（布局/行为参照 SunUEFI BSD 设计自行实现）。
 */
#ifndef CHV_PICKER_H
#define CHV_PICKER_H

#include <stdint.h>

#define CHV_PICK_FB_BASE   0xD5100000ULL
#define CHV_PICK_FB_WIDTH  3000u
#define CHV_PICK_FB_HEIGHT 2120u

#define CHV_PICK_TARGET_ANDROID 0u
#define CHV_PICK_TARGET_UEFI    1u

/*
 * 3 秒图形选择页。DefaultTarget = 请求页仲裁结果（0=Android,1=UEFI）。
 * 返回最终选择（0/1）。CanDraw 失败/计数频率非法 = 原样返回默认值。
 * KeysAllowed = 键配方可用（ChvKeysStart 成功）；失败 = 只画页不等键。
 */
unsigned ChvPickerChoose(unsigned DefaultTarget, int KeysAllowed, uint64_t CntFreq);

/*
 * 收尾：擦除控件区（按钮/倒计时/提示行），画状态行（STARTING UEFI/ANDROID），
 * 保留品牌与标题，全屏 cvac+dsb。调用方随后按 v6 不变量交棒。
 */
void ChvPickerFinish(unsigned Selection);

#endif /* CHV_PICKER_H */
