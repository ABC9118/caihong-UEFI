/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— 有界只读 FDT walker（GUI 批，2026-12-26）。
 * 设计输入与常量三证见 chv_fdt.h。实现纪律（v6 门控继承 + 扩展）：
 *   - 全限界：每个偏移/长度先界后读，垃圾 DTB = 结构非法 = 空结果，永不 fault；
 *   - byte-wise 读取（-mstrict-align；FDT 属性仅 4 字节对齐）；
 *   - 单遍扫描，节点分类栈（根/chosen/reserved-memory/splash_region/soc/spmi）；
 *   - 重复节点/属性计数否决（chosen!=1 或 bootargs!=1 = 门控不生效）；
 *   - bootargs 门控优先级：bootmonitor.bootmode=recovery|poweroff_cg（STOCK
 *     直通）> sunuefi.boot=uefi（强制 UEFI）> 无（NONE，走请求页语义）。
 */
#include "chv_fdt.h"
#include <stddef.h>   /* freestanding NULL（CI 独立 TU 编译门 round 1 修复） */

static uint32_t Be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t Be64(const uint8_t *p)
{
  return ((uint64_t)Be32(p) << 32) | (uint64_t)Be32(p + 4);
}

/* p[0,n) 是否逐字等于 NUL 结尾字面量（n = 界内实测长度）。 */
static int Eq(const uint8_t *p, uint32_t n, const char *s)
{
  uint32_t i = 0;
  while (s[i]) {
    if (i >= n || p[i] != (uint8_t)s[i]) return 0;
    ++i;
  }
  return i == n;
}

/* bootargs 值内找 key=val token（边界 = 串首/空格/NUL/串尾；v6 同纪律）。 */
static int HasToken(const uint8_t *s, uint32_t len, const char *key, const char *val)
{
  uint32_t kl = 0, vl = 0;
  while (key[kl]) ++kl;
  while (val[vl]) ++vl;
  if (kl == 0 || vl == 0 || kl + 1 + vl > len) return 0;
  for (uint32_t i = 0; i + kl + 1 + vl <= len; ++i) {
    if (i != 0 && s[i - 1] != ' ') continue;
    uint32_t j;
    for (j = 0; j < kl; ++j)
      if (s[i + j] != (uint8_t)key[j]) break;
    if (j != kl || s[i + kl] != '=') continue;
    for (j = 0; j < vl; ++j)
      if (s[i + kl + 1 + j] != (uint8_t)val[j]) break;
    if (j != vl) continue;
    uint32_t end = i + kl + 1 + vl;
    if (end == len || s[end] == ' ' || s[end] == 0) return 1;
  }
  return 0;
}

/* SunUEFI BootSelect.c:178-186 同形期望表（本机 acpi/resource-map.csv L7935 逐字一致）。 */
static const uint32_t SpmiRegExpected[10] = {
  0x0C42D000u, 0x00004000u,
  0x0C400000u, 0x00003000u,
  0x0C500000u, 0x00400000u,
  0x0C440000u, 0x00080000u,
  0x0C4C0000u, 0x00010000u
};

ChvFdtResult ChvFdtWalk(const uint8_t *dtb, uint32_t avail)
{
  ChvFdtResult R;
  R.Gate = CHV_GATE_NONE;
  R.Proofs = 0;
  R.InitrdStart = 0;
  R.InitrdBytes = 0;

  if (dtb == NULL || avail < 40u) return R;
  if (Be32(dtb + 0) != 0xD00DFEEDu) return R;

  uint32_t total = Be32(dtb + 4), stru = Be32(dtb + 8), strs = Be32(dtb + 12),
           rsv = Be32(dtb + 16), strbytes = Be32(dtb + 32),
           strubytes = Be32(dtb + 36);
  if (total < 40u || total > avail || total > CHV_FDT_MAX) return R;
  if (stru < 40u || strs < 40u || rsv < 40u) return R;
  if ((stru & 3u) || (strs & 3u) || (rsv & 7u)) return R;
  if (strubytes < 40u || strubytes > total - stru) return R;
  if (strbytes > total - strs) return R;
  if (rsv > total) return R;

  const uint8_t *se = dtb + stru + strubytes;   /* 结构界 */
  const uint8_t *ss = dtb + strs;               /* 字符串表 */
  uint32_t cur = stru, depth = 0;
  unsigned char kind[16];                       /* 节点分类栈 */
  kind[0] = 0;                                  /* 根 */
  int chosen_cnt = 0, splash_cnt = 0, spmi_cnt = 0, args_cnt = 0;
  int fb_reg_ok = 0, spmi_reg_ok = 0, ee_ok = 0, bus_ok = 0;
  int stock = 0, force_uefi = 0;
  int initrd_start_seen = 0, initrd_end_seen = 0;
  uint64_t initrd_start = 0, initrd_end = 0;
  int finished = 0;

  while (cur + 4 <= (uint32_t)(se - dtb)) {
    uint32_t tok = Be32(dtb + cur);
    cur += 4;

    if (tok == 1u) {                             /* FDT_BEGIN_NODE */
      uint32_t nstart = cur;
      while (cur < (uint32_t)(se - dtb) && dtb[cur]) ++cur;
      if (cur >= (uint32_t)(se - dtb)) return R; /* 名字无 NUL = 非法 */
      uint32_t nlen = cur - nstart;
      ++cur;
      cur = (cur + 3u) & ~3u;
      if (cur > (uint32_t)(se - dtb) || depth + 1 >= 16) return R;
      unsigned char k = 0;
      if (depth == 0) {
        if (nlen != 0) return R;                 /* 根名必须空 */
      } else {
        unsigned char parent = kind[depth];
        if (parent == 0u && Eq(dtb + nstart, nlen, "chosen")) { k = 1; ++chosen_cnt; }
        else if (parent == 0u && Eq(dtb + nstart, nlen, "reserved-memory")) { k = 2; }
        else if (parent == 2u && Eq(dtb + nstart, nlen, "splash_region")) { k = 3; ++splash_cnt; }
        else if (parent == 0u && Eq(dtb + nstart, nlen, "soc")) { k = 4; }
        else if (parent == 4u && Eq(dtb + nstart, nlen, "qcom,spmi@c42d000")) { k = 5; ++spmi_cnt; }
      }
      kind[depth + 1] = k;
      ++depth;
    } else if (tok == 2u) {                      /* FDT_END_NODE */
      if (depth == 0) return R;
      --depth;
    } else if (tok == 3u) {                      /* FDT_PROP */
      if (cur + 8 > (uint32_t)(se - dtb)) return R;
      uint32_t len = Be32(dtb + cur), nameoff = Be32(dtb + cur + 4);
      cur += 8;
      if (nameoff >= strbytes) return R;
      if (len > (uint32_t)(se - dtb) - cur) return R;   /* 属性值限结构界 */
      const uint8_t *val = dtb + cur;
        /* 属性名：字符串表内界 + NUL 必需（名字长度 = NUL 偏移 nlen；
           Eq = 精确等长匹配，nmax 仅作扫描界，不能当名字长度）。 */
        const uint8_t *nm = ss + nameoff;
        uint32_t nmax = strbytes - nameoff;
        uint32_t nlen = 0;
        while (nlen < nmax && nm[nlen]) ++nlen;
        if (nlen >= nmax) return R;                /* 名字无 NUL = 非法 */
        unsigned char k = kind[depth];
        if (k == 1u) {                             /* /chosen 属性 */
          if (Eq(nm, nlen, "bootargs")) {
            ++args_cnt;
            if (len == 0 || dtb[cur + len - 1] != 0) return R; /* 必须 NUL 收尾 */
            if (HasToken(val, len, "bootmonitor.bootmode", "recovery") ||
                HasToken(val, len, "bootmonitor.bootmode", "poweroff_cg"))
              stock = 1;
            else if (HasToken(val, len, "sunuefi.boot", "uefi"))
              force_uefi = 1;
          } else if (Eq(nm, nlen, "linux,initrd-start")) {
            if ((len != 4 && len != 8) || initrd_start_seen) return R;
            initrd_start = (len == 8) ? Be64(val) : Be32(val);
            initrd_start_seen = 1;
          } else if (Eq(nm, nlen, "linux,initrd-end")) {
            if ((len != 4 && len != 8) || initrd_end_seen) return R;
            initrd_end = (len == 8) ? Be64(val) : Be32(val);
            initrd_end_seen = 1;
          }
        } else if (k == 3u) {                      /* /reserved-memory/splash_region */
          if (Eq(nm, nlen, "reg")) {
            if (len == 16 && Be64(val) == CHV_FB_BASE && Be64(val + 8) == CHV_FB_SIZE)
              ++fb_reg_ok;
          }
        } else if (k == 5u) {                      /* /soc/qcom,spmi@c42d000 */
          if (Eq(nm, nlen, "reg")) {
            if (len == 80) {
              int ok = 1;
              for (unsigned i = 0; i < 10; ++i)
                if (Be32(val + 4 * i) != SpmiRegExpected[i]) { ok = 0; break; }
              if (ok) ++spmi_reg_ok;
            }
          } else if (Eq(nm, nlen, "qcom,ee")) {
            if (len == 4 && Be32(val) == 0) ++ee_ok;
          } else if (Eq(nm, nlen, "qcom,bus-id")) {
            if (len == 4 && Be32(val) == 0) ++bus_ok;
          }
        }
      cur += (len + 3u) & ~3u;
      if (cur > (uint32_t)(se - dtb)) return R;
    } else if (tok == 4u) {                      /* FDT_NOP */
      continue;
    } else if (tok == 9u) {                      /* FDT_END */
      finished = 1;
      break;
    } else {
      return R;                                  /* 未知 token = 非法 */
    }
  }

  if (!finished || depth != 0) return R;
  if (initrd_start_seen != initrd_end_seen) return R;
  if (initrd_start_seen && initrd_end <= initrd_start) return R;

  if (chosen_cnt == 1 && args_cnt == 1) {
    if (stock) R.Gate = CHV_GATE_STOCK;
    else if (force_uefi) R.Gate = CHV_GATE_UEFI;
  }
  if (splash_cnt == 1 && fb_reg_ok == 1) R.Proofs |= CHV_PROOF_FB;
  if (spmi_cnt == 1 && spmi_reg_ok == 1 && ee_ok == 1 && bus_ok == 1)
    R.Proofs |= CHV_PROOF_KEYS;
  if (initrd_start_seen) {
    R.InitrdStart = initrd_start;
    R.InitrdBytes = initrd_end - initrd_start;
  }
  return R;
}
