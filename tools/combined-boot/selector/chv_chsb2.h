/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— CHSB2 请求页协议读者（GUI 批，2026-12-26）。
 *
 * 页布局不变：boot 分区相对 0x23F1000（LBA 73608）4 KiB。记录 v2（64B）：
 *   u32 magic 'CHSB'（0x43485342，v1 兼容保留）
 *   u32 version = 2            @4
 *   u32 size = 64              @8
 *   u32 target (0=Android,1=UEFI) @12
 *   u64 seq（单调增，掩码 0x7FFFFFFFFFFFFFFF）@16
 *   u8  generation[16]（FD sha256 前 16 字节；全零 = 未绑定）@24
 *   u32 crc32（[40,44) 归零后对整个 64B 记录计算）@40
 *   u8  reserved[20]（必须零）@44
 *
 * v1 兼容（CHSB：magic/target/@4/~target/@8/seq u32/@12，余零）：
 *   v2 的 version@4==2 与 v1 的 target@4∈{0,1} 互斥（v1 target=2 本就非法），
 *   先试 v2 仲裁、失败回落 v1 映射，皆败 = NONE（Android 安全基线，不变砖）。
 *
 * 读者语义（定案 §2.1 / SunUEFI NEXTv1 同形）：读不消费；消费是写者的
 * 独立操作（bootswitch/CaiHongSetDefault/菜单动作条目）。撕裂/半写/
 * 垃圾/CRC 失败一律 NONE。纯 C 无库调用，host 可测（test_main.c）。
 * 页指针全程 volatile 限定（请求页直读纪律=v11 读者同口径；MMU-off
 * byte-wise，-mstrict-align）。
 *
 * SPDX 与上游无关，本工程原创（协议语义参照 SunUEFI NEXTv1 BSD 设计自行实现）。
 */
#ifndef CHV_CHSB2_H
#define CHV_CHSB2_H

#include <stdint.h>

#define CHV_PAGE_BYTES     4096u
#define CHV_REC_BYTES      64u
#define CHV_MAGIC          0x43485342u   /* 'CHSB' */
#define CHV_VER2           2u
#define CHV_TARGET_ANDROID 0u
#define CHV_TARGET_UEFI    1u
#define CHV_TARGET_NONE    0xFFu
#define CHV_GEN_BYTES      16u

/* 读者结果码 */
#define CHV_PAGE_NONE 0u   /* 无效/缺失/v1+v2 皆败 → Android 基线 */
#define CHV_PAGE_V1   1u   /* v1 记录（迁移期；写者写出即升级 v2） */
#define CHV_PAGE_V2   2u   /* v2 记录 */

typedef struct {
  uint32_t Target;               /* CHV_TARGET_ANDROID / CHV_TARGET_UEFI / NONE */
  uint64_t Seq;
  uint8_t  Generation[CHV_GEN_BYTES];
} ChvPageReq;

/* IEEE CRC32（reflected，多项式 0xEDB88320）——与 packer/bootswitch/SetDefault 同式。 */
uint32_t ChvCrc32(const uint8_t *p, uint32_t n);

/*
 * 读一页（4096 可读）的请求记录。out 可选（NULL = 只判有效性）。
 * 返回 CHV_PAGE_NONE / CHV_PAGE_V1 / CHV_PAGE_V2。
 * 无写、无分配、无硬件访问（host 可测）。
 */
unsigned ChvReadRequestPage(volatile const uint8_t *page, ChvPageReq *out);

#endif /* CHV_CHSB2_H */
