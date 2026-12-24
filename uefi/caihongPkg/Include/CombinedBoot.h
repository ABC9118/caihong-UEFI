/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 boot 共享常数头（R3 批 #102，2026-12-24）。
 *
 * 消费方：
 *   - Library/CaiHongPlatformBootManagerLib（菜单动作条目注册）
 *   - Applications/CaiHongSetDefault（请求页写入薄应用）
 *
 * 常量来源（同设备活体验证，非推测）：
 *   - tools/combined-boot/selector/bootselect.c（选择器 v5，消费端）
 *   - tools/combined-boot/windows/bootswitch.ps1（Windows 侧写入端先例）
 *   - docs/forensics-2026-12-24-live.md §2（部署 boot_b 布局字节级破译）
 *   - docs/combined-boot-menu-plan.md（布局口径钉死记录）
 *
 * 布局（boot 分区相对偏移）：
 *   0x0000000  v4 boot image 头（ANDROID! magic @0）
 *   0x0001000  kernel 数据起点（Image 头；code1 @ Image+0x08）
 *   0x23F1000  请求页 4 KiB（CHSB 协议，LBA 73608）
 *   0x2401000  选择器槽 64 KiB（v5 4272B）
 *   0x2411000  BootShim 112B
 *   0x2411070  产品 FD（4 MiB）
 *   0x2812000  kernel_size（合体尾部）
 */

#ifndef _CAIHONG_COMBINED_BOOT_H_
#define _CAIHONG_COMBINED_BOOT_H_

//
// 请求页协议（CHSB）。格式：u32 magic / u32 target / u32 ~target / u32 seq。
// 选择器消费语义：magic 不符、全零、半写、垃圾值一律回落 Android（不变砖）。
//
#define CH_COMBINED_REQ_MAGIC       0x43485342u   // 'CHSB'
#define CH_COMBINED_REQ_LBA         73608u        // 0x23F1000 / 0x200（分区相对）
#define CH_COMBINED_REQ_SIZE        0x1000u
#define CH_COMBINED_TARGET_ANDROID  0u
#define CH_COMBINED_TARGET_UEFI     1u
#define CH_COMBINED_SEQ_MASK        0x7FFFFFFFu   // bootswitch.ps1 同款 seq 递增掩码

// 合体镜像 kernel 段布局（分区相对）。
#define CH_COMBINED_KERNEL_DATA_OFF 0x1000u       // v4 头后 kernel 数据起点
#define CH_COMBINED_CODE1_OFF       0x08u         // arm64 Image 头 code1（8 字节域）
#define CH_COMBINED_SELECTOR_KREL   0x2401000u    // 选择器槽（64 KiB）
#define CH_COMBINED_SHIM_KREL       0x2411000u    // BootShim（112B）
#define CH_COMBINED_FD_KREL         0x2411070u    // 产品 FD（4 MiB）
#define CH_COMBINED_KERNEL_SIZE     0x2812000u    // kernel_size（合体尾部）
#define CH_COMBINED_ZONE_BASE       0x2400000u    // 合体布局区 [base, kernel_size)
// 原厂 code1 目标 = stext +0x1C3AFC4（落合体区外——门控判别依据）。

// 门控用 magic。
#define CH_COMBINED_BOOT_MAGIC      "ANDROID!"    // boot image 头 magic（分区 LBA 0）
#define CH_COMBINED_GPT_SIGNATURE   "EFI PART"

// 动作薄应用 FV 文件 GUID（与 Applications/CaiHongSetDefault/
// CaiHongSetDefault.inf FILE_GUID 逐字一致——库经此构造 FvFile
// 设备路径注册动作条目；单一来源防漂移）。
#define CH_COMBINED_SETDEFAULT_FILE_GUID \
  { 0x9F4B3C2D, 0x5E6F, 0x4A70, { 0x8B, 0x1C, 0x3D, 0x4E, 0x5F, 0x60, 0x71, 0x82 } }

#endif
