/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— 有界只读 FDT walker（GUI 批，2026-12-26）。
 *
 * 职责（单遍扫描，全部纯只读、byte-wise、永不 fault）：
 *   1) bootargs 门控：bootmonitor.bootmode=recovery|poweroff_cg → STOCK 直通
 *     （原厂特殊 bootmode 优先于一切，根治 recovery 边界——蓝图 R1/定案 §6；
 *      充电态不画页不轮询）；sunuefi.boot=uefi → 强制 UEFI（显式路由，
 *      覆盖请求页，调试通道）。
 *   2) splash_region 证明：/reserved-memory/splash_region reg == 0xD5100000/
 *      0x2B00000 → FB 证明（图形 picker 的前提；不符 = 不画页，回落 v6 键行为）。
 *   3) SPMI 节点证明：/soc/qcom,spmi@c42d000 五段 reg + qcom,ee=0 +
 *      qcom,bus-id=0 → KEYS 证明（键配方常量与真机 DTB 一致性背书）。
 *   4) initrd 范围采集（android 支路 earlycon 类未来扩展用，本批不消费）。
 *
 * 常量来源（三证）：acpi/resource-map.csv L446（splash_region reg 逐字）/
 * L7935（spmi 五段 reg 逐字）+ docs/verification-matrix.md V-DISP-1/2
 * （run#21 GOP 实测 0xD5100000/3000x2120）+ docs/input-device-analysis.md
 * L70（SPMI 配方）；bootargs video=vfb 闲置参数 = 审计 S6 活体 cmdline 记录。
 * 与 SunUEFI BootSelect.c walker 同族设计（BSD 参照重写，常量按本机 DTB 重导——
 * 他们 piano = 0xFC800000/3200x2136，本机 = 0xD5100000/3000x2120，设备相关禁抄）。
 *
 * 威胁模型：DTB 由 ABL 受信传递（v6 门控同口径，审查 M-F3 记录）；walker
 * 自身全限界，垃圾指针 = 结构非法 = 返回空结果（Gate=NONE/Proofs=0），
 * 调用方回落 v6 语义。freestanding 纯 C，host 可测。
 */
#ifndef CHV_FDT_H
#define CHV_FDT_H

#include <stdint.h>

#define CHV_FDT_MAX       0x200000u     /* 2 MiB 界（SunUEFI 同值类） */
#define CHV_FB_BASE       0xD5100000ULL /* dt-live splash_region（本机三证） */
#define CHV_FB_SIZE       0x2B00000ULL  /* 43 MiB 显示保留区 */

/* 门控优先级：STOCK 直通 > UEFI 强制 > 请求页（NONE = 门控不生效） */
#define CHV_GATE_NONE  0u
#define CHV_GATE_STOCK 1u               /* recovery/充电：直通原厂内核 */
#define CHV_GATE_UEFI  2u               /* sunuefi.boot=uefi：强制 UEFI */

/* 证明位 */
#define CHV_PROOF_FB   0x01u            /* splash_region reg 逐字匹配 */
#define CHV_PROOF_KEYS 0x02u            /* SPMI 节点五段 reg+ee+bus-id 匹配 */

typedef struct {
  uint32_t Gate;
  uint32_t Proofs;
  uint64_t InitrdStart, InitrdBytes;
} ChvFdtResult;

/* 有界只读遍历。dtb=NULL/非法/越界 = 全零结果（Gate=NONE，Proofs=0）。 */
ChvFdtResult ChvFdtWalk(const uint8_t *dtb, uint32_t avail);

#endif /* CHV_FDT_H */
