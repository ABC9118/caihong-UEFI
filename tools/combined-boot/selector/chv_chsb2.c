/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— CHSB2 请求页协议读者（GUI 批，2026-12-26）。
 * 规格与许可纪律见 chv_chsb2.h。字节读取全部 byte-wise（MMU-off 对齐纪律，
 * -mstrict-align；SunUEFI 对齐血案 ESR=0x96000021 同类防范）；页指针
 * volatile 限定全程保持（签名链 Rd32/Rd64/ValidV2/ValidV1/读者同口径，
 * 与 bootselect.c 调用站 v11 volatile cast 对齐——CI 编译门 round 1 修复）。
 */
#include "chv_chsb2.h"
#include <stddef.h>   /* freestanding NULL（CI 独立 TU 编译门 round 1 修复） */

static uint32_t Rd32(volatile const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t Rd64(volatile const uint8_t *p)
{
  return (uint64_t)Rd32(p) | ((uint64_t)Rd32(p + 4) << 32);
}

uint32_t ChvCrc32(const uint8_t *p, uint32_t n)
{
  uint32_t crc = 0xFFFFFFFFu;
  for (uint32_t i = 0; i < n; ++i) {
    crc ^= p[i];
    for (unsigned b = 0; b < 8; ++b)
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

/* v2 记录有效性：字段界 + CRC（[40,44) 归零）+ reserved 零 + 防回退。 */
static int ValidV2(volatile const uint8_t *p)
{
  if (Rd32(p + 0) != CHV_MAGIC || Rd32(p + 4) != CHV_VER2 ||
      Rd32(p + 8) != CHV_REC_BYTES)
    return 0;
  uint32_t target = Rd32(p + 12);
  if (target != CHV_TARGET_ANDROID && target != CHV_TARGET_UEFI)
    return 0;
  for (unsigned i = 44; i < CHV_REC_BYTES; ++i)
    if (p[i] != 0)
      return 0;                       /* reserved 非零 = 撕裂/垃圾 */
  uint8_t rec[CHV_REC_BYTES];
  for (unsigned i = 0; i < CHV_REC_BYTES; ++i) rec[i] = p[i];
  rec[40] = rec[41] = rec[42] = rec[43] = 0;   /* CRC 域按零计算 */
  if (ChvCrc32(rec, CHV_REC_BYTES) != Rd32(p + 40))
    return 0;
  uint64_t seq = Rd64(p + 16);
  if (seq == 0 && target != CHV_TARGET_ANDROID)
    return 0;                         /* seq=0 仅允许 target=0（防回退） */
  return 1;
}

/* v1 记录（CHSB：magic/target/@4/~target/@8/seq u32/@12，余零）。 */
static int ValidV1(volatile const uint8_t *p)
{
  if (Rd32(p + 0) != CHV_MAGIC)
    return 0;
  uint32_t target = Rd32(p + 4);
  if (target != CHV_TARGET_ANDROID && target != CHV_TARGET_UEFI)
    return 0;
  if (Rd32(p + 8) != (target ^ 0xFFFFFFFFu))
    return 0;
  return 1;
}

unsigned ChvReadRequestPage(volatile const uint8_t *page, ChvPageReq *out)
{
  if (out != NULL) {
    out->Target = CHV_TARGET_NONE;
    out->Seq = 0;
    for (unsigned i = 0; i < CHV_GEN_BYTES; ++i) out->Generation[i] = 0;
  }
  if (page == NULL)
    return CHV_PAGE_NONE;

  if (ValidV2(page)) {
    if (out != NULL) {
      out->Target = Rd32(page + 12);
      out->Seq = Rd64(page + 16);
      for (unsigned i = 0; i < CHV_GEN_BYTES; ++i)
        out->Generation[i] = page[24 + i];
    }
    return CHV_PAGE_V2;
  }
  if (ValidV1(page)) {
    if (out != NULL) {
      out->Target = Rd32(page + 4);
      out->Seq = Rd32(page + 12);
      /* generation 全零 = 未绑定（迁移期形态，读者接受） */
    }
    return CHV_PAGE_V1;
  }
  return CHV_PAGE_NONE;
}
