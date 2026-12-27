/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 boot 共享常数头（R3 批 #102，2026-12-24；CHSB2 升级 GUI 批，
 * 2026-12-26）。
 *
 * 消费方：
 *   - Library/CaiHongPlatformBootManagerLib（菜单动作条目注册）
 *   - Applications/CaiHongSetDefault（请求页写入薄应用）
 *   - Applications/CaiHongBootMenu（图形菜单应用：动作条目派发 + 页只读行）
 *
 * 常量来源（同设备活体验证，非推测）：
 *   - tools/combined-boot/selector/bootselect.c（选择器 v5/v6/v7，消费端）
 *   - tools/combined-boot/windows/bootswitch.ps1（Windows 侧写入端先例）
 *   - docs/forensics-2026-12-24-live.md §2（部署 boot_b 布局字节级破译）
 *   - docs/combined-boot-menu-plan.md（布局口径钉死记录）
 *   - acpi/resource-map.csv L446/L7935 + docs/verification-matrix.md V-DISP-1/2（splash_region/SPMI 三证，GUI 批常量固化）
 *
 * 布局（boot 分区相对偏移）：
 *   0x0000000  v4 boot image 头（ANDROID! magic @0）
 *   0x0001000  kernel 数据起点（Image 头；code1 @ Image+0x08）
 *   0x23F1000  请求页 4 KiB（CHSB v1 / CHSB2 v2 协议，LBA 73608）
 *   0x2401000  选择器槽 64 KiB（v7 图形 picker）
 *   0x2411000  BootShim（112B）
 *   0x2411070  产品 FD（4 MiB）
 *   0x2812000  kernel_size（合体尾部）
 */

#ifndef _CAIHONG_COMBINED_BOOT_H_
#define _CAIHONG_COMBINED_BOOT_H_

//
// 请求页协议。
//
// CHSB v1（历史形态，仍被读者兼容映射）：u32 magic / u32 target /
//   u32 ~target / u32 seq。选择器消费语义：magic 不符、全零、半写、垃圾值
//   一律回落 Android（不变砖）。
//
// CHSB2 v2（GUI 批 2026-12-26；定案 §2.1 钦定 R2 升级 = NEXTv1 式 seq +
//   generation + CRC32 单页形态——SunUEFI NEXTv1 语义，存储定页位置不变）：
//   u32 magic 'CHSB'（0x43485342，v1 兼容保留）@0
//   u32 version = 2                                @4
//   u32 size = 64                                  @8
//   u32 target（0=Android，1=UEFI；值域不扩）     @12
//   u64 seq（单调增，掩码 CH_COMBINED_SEQ2_MASK）  @16
//   u8  generation[16]（FD sha256 前 16 字节；     @24
//      全零 = 未绑定：迁移期/v1 升级页读者接受）
//   u32 crc32（[40,44) 归零后对整个 64B 记录计算） @40
//   u8  reserved[20]（必须零）                    @44
//
// 仲裁优先级（读者）：v2 记录全检（magic/ver/size/target 界/crc/reserved 零/
//   seq=0 仅允许 target=0 防回退）→ v1 兼容映射（magic/target/~target）→
//   皆败 = NONE（Android 安全基线）。v2 的 version@4==2 与 v1 的 target@4∈{0,1}
//   互斥（v1 target=2 本就非法），无歧义。读不消费；消费是写者的独立操作。
//
// 写者矩阵：packer（构建期，generation=FD sha256[:16]，seq=1）；
//   bootswitch.ps1（Windows 工程通道：v2 页保留 generation，v1/零页按分区
//   内 FD 区现算 sha256[:16]）；CaiHongSetDefault（UEFI 产品通道：保留
//   generation，seq++，双槽，M4 门控）。任何写者写出即升级 v2。
//
#define CH_COMBINED_REQ_MAGIC       0x43485342u   // 'CHSB'
#define CH_COMBINED_REQ_LBA         73608u        // 0x23F1000 / 0x200（分区相对）
#define CH_COMBINED_REQ_SIZE        0x1000u
#define CH_COMBINED_TARGET_ANDROID  0u
#define CH_COMBINED_TARGET_UEFI     1u
#define CH_COMBINED_SEQ_MASK        0x7FFFFFFFu   // v1 seq u32 递增掩码

// CHSB2 v2 记录常数
#define CH_COMBINED_REQ_VER2        2u
#define CH_COMBINED_REQ_REC_SIZE    64u
#define CH_COMBINED_REQ_CRC_OFF     40u
#define CH_COMBINED_GEN_BYTES       16u
#define CH_COMBINED_SEQ2_MASK       0x7FFFFFFFFFFFFFFFULL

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

// 图形菜单应用 FV 文件 GUID（GUI 批；dsc PcdBootManagerMenuFile 交换目标，
// 字节序 = dsc packed 形式 1C 2A 4E 6F 5D 3B 9A 4E 8C 1F 2B 3D 4E 5F 60 71）。
// stock BootManagerMenuApp 仍驻 FD（回滚 = dsc 该 PCD 行还原）。
#define CH_COMBINED_BOOTMENU_FILE_GUID \
  { 0x6F4E2A1C, 0x3B5D, 0x4E9A, { 0x8C, 0x1F, 0x2B, 0x3D, 0x4E, 0x5F, 0x60, 0x71 } }

#endif
