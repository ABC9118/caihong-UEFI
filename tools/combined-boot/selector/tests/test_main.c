/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— 宿主逻辑单测（GUI 批，2026-12-26）。
 *
 * 纯 C 模块（chv_fdt / chv_chsb2）的宿主断言套件：make host-test 编译运行
 * （CI 步；本机禁构建纪律不变——宿主单测也只在 CI 跑）。
 * FDT 用例 = 合成最小 blob（builder 在文件内），不依赖任何真机 DTB 采集件
 * （脱敏纪律）；常量期望值 = repo 证据三证（acpi/resource-map.csv 逐字 +
 * verification-matrix V-DISP 活体 + 审计归档）。
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "chv_chsb2.h"
#include "chv_fdt.h"

static int g_pass;
#define CHECK(cond) do { if (!(cond)) { \
  fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); return 1; } } while (0)
#define PASS(name) do { ++g_pass; printf("PASS %s\n", name); } while (0)

/* ---------------- CHSB2 协议用例 ---------------- */

static int t_chsb2(void)
{
  uint8_t page[CHV_PAGE_BYTES];
  ChvPageReq r;

  /* t1: 合法 v2（target=1, seq=7, generation 图案） */
  memset(page, 0, sizeof(page));
  {
    uint32_t v;
    uint64_t s;
    v = CHV_MAGIC;       memcpy(page + 0, &v, 4);
    v = CHV_VER2;        memcpy(page + 4, &v, 4);
    v = CHV_REC_BYTES;   memcpy(page + 8, &v, 4);
    v = CHV_TARGET_UEFI; memcpy(page + 12, &v, 4);
    s = 7;               memcpy(page + 16, &s, 8);
    for (unsigned i = 0; i < CHV_GEN_BYTES; ++i) page[24 + i] = (uint8_t)(0xA0u + i);
    { /* crc over record with [40,44) zeroed */
      uint8_t rec[CHV_REC_BYTES];
      memcpy(rec, page, CHV_REC_BYTES);
      memset(rec + 40, 0, 4);
      v = ChvCrc32(rec, CHV_REC_BYTES);
    }
    memcpy(page + 40, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_V2);
  CHECK(r.Target == CHV_TARGET_UEFI && r.Seq == 7);
  CHECK(r.Generation[0] == 0xA0 && r.Generation[15] == 0xAF);
  PASS("chsb2-v2-valid");

  /* t2: v2 target=0 seq=0 允许（防回退边界） */
  {
    uint32_t v = CHV_TARGET_ANDROID;
    memcpy(page + 12, &v, 4);
    memset(page + 16, 0, 8);
    uint8_t rec[CHV_REC_BYTES];
    memcpy(rec, page, CHV_REC_BYTES);
    memset(rec + 40, 0, 4);
    v = ChvCrc32(rec, CHV_REC_BYTES);
    memcpy(page + 40, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_V2);
  CHECK(r.Target == CHV_TARGET_ANDROID && r.Seq == 0);
  PASS("chsb2-v2-seq0-android");

  /* t3: v2 seq=0 target=1 → 拒绝 */
  {
    uint32_t v = CHV_TARGET_UEFI;
    memcpy(page + 12, &v, 4);
    uint8_t rec[CHV_REC_BYTES];
    memcpy(rec, page, CHV_REC_BYTES);
    memset(rec + 40, 0, 4);
    v = ChvCrc32(rec, CHV_REC_BYTES);
    memcpy(page + 40, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-v2-seq0-uefi-rejected");

  /* t4: CRC 破坏 → NONE */
  page[12] ^= 0xFFu;
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-torn-crc");

  /* t5: reserved 非零 → NONE */
  page[12] ^= 0xFFu;
  page[44] = 1;
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-reserved-nonzero");

  /* t6: ver=3 → v2/v1 皆败 → NONE */
  page[44] = 0;
  {
    uint32_t v = 3u;
    memcpy(page + 4, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-bad-version");

  /* t7: v1 兼容页（magic/target/~target/seq u32，余零） */
  memset(page, 0, sizeof(page));
  {
    uint32_t v;
    v = CHV_MAGIC;       memcpy(page + 0, &v, 4);
    v = CHV_TARGET_UEFI; memcpy(page + 4, &v, 4);
    v = CHV_TARGET_UEFI ^ 0xFFFFFFFFu; memcpy(page + 8, &v, 4);
    v = 0x1234u;         memcpy(page + 12, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_V1);
  CHECK(r.Target == CHV_TARGET_UEFI && r.Seq == 0x1234);
  CHECK(r.Generation[0] == 0 && r.Generation[15] == 0);
  PASS("chsb2-v1-compat");

  /* t8: v1 inv 不自洽 → NONE */
  page[8] = 0;
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-v1-inv-broken");

  /* t9: 全零页 → NONE（Android 基线） */
  memset(page, 0, sizeof(page));
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  CHECK(r.Target == CHV_TARGET_NONE);
  PASS("chsb2-zero-page");

  /* t10: size 字段错 → NONE */
  {
    uint32_t v = 65u;
    memcpy(page + 8, &v, 4);
  }
  CHECK(ChvReadRequestPage(page, &r) == CHV_PAGE_NONE);
  PASS("chsb2-bad-size");

  /* 静态断言：记录/页尺寸 ABI */
  static_assert(CHV_REC_BYTES == 64u, "rec");
  static_assert(CHV_PAGE_BYTES == 4096u, "page");
  PASS("chsb2-static-abi");
  return 0;
}

/* ---------------- 合成 FDT builder ---------------- */

#define FDT_BEGIN_NODE 1u
#define FDT_END_NODE   2u
#define FDT_PROP       3u
#define FDT_NOP        4u
#define FDT_END        9u

static uint8_t  g_fdt[65536];
static uint32_t g_stru, g_stru_len;
static char     g_strs[1024];
static uint32_t g_str_len;

static void w32be(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)v;
}
static void w64be(uint8_t *p, uint64_t v)
{
  w32be(p, (uint32_t)(v >> 32));
  w32be(p + 4, (uint32_t)v);
}
static void align4(void)
{
  while (g_stru_len & 3u) g_fdt[g_stru + g_stru_len++] = 0;
}
static uint32_t str_intern(const char *s)
{
  uint32_t n = (uint32_t)strlen(s) + 1u;
  if (g_str_len + n > sizeof(g_strs)) return 0xFFFFFFFFu;
  memcpy(g_strs + g_str_len, s, n);
  uint32_t off = g_str_len;
  g_str_len += n;
  return off;
}
static void emit_begin(const char *name)
{
  uint32_t n = (uint32_t)strlen(name);
  w32be(g_fdt + g_stru + g_stru_len, FDT_BEGIN_NODE);
  g_stru_len += 4;
  memcpy(g_fdt + g_stru + g_stru_len, name, n + 1u);
  g_stru_len += n + 1u;
  align4();
}
static void emit_end(void)
{
  w32be(g_fdt + g_stru + g_stru_len, FDT_END_NODE);
  g_stru_len += 4;
}
static void emit_prop(const char *name, const uint8_t *val, uint32_t len)
{
  uint32_t nameoff = str_intern(name);
  w32be(g_fdt + g_stru + g_stru_len, FDT_PROP);
  w32be(g_fdt + g_stru + g_stru_len + 4, len);
  w32be(g_fdt + g_stru + g_stru_len + 8, nameoff);
  g_stru_len += 12;
  memcpy(g_fdt + g_stru + g_stru_len, val, len);
  g_stru_len += len;
  align4();
}
static void emit_prop_str(const char *name, const char *s)
{
  uint32_t n = (uint32_t)strlen(s) + 1u;
  emit_prop(name, (const uint8_t *)s, n);
}
static uint32_t finish_fdt(void)
{
  w32be(g_fdt + g_stru + g_stru_len, FDT_END);
  g_stru_len += 4;
  align4();
  uint32_t strs_off = g_stru + g_stru_len;
  uint32_t strs_aligned = (strs_off + 3u) & ~3u;
  memcpy(g_fdt + strs_aligned, g_strs, g_str_len);
  uint32_t total = strs_aligned + ((g_str_len + 3u) & ~3u);
  w32be(g_fdt + 0, 0xD00DFEEDu);
  w32be(g_fdt + 4, total);
  w32be(g_fdt + 8, g_stru);
  w32be(g_fdt + 12, strs_aligned);
  w32be(g_fdt + 16, 40u);      /* off_mem_rsvmap */
  w32be(g_fdt + 20, 17u);
  w32be(g_fdt + 24, 16u);
  w32be(g_fdt + 28, 0u);
  w32be(g_fdt + 32, g_str_len);
  w32be(g_fdt + 36, g_stru_len);
  memset(g_fdt + 40, 0, 16);   /* reserve terminator */
  return total;
}

/* 用例骨架：根 → chosen(bootargs) [+ reserved-memory/splash_region] [+ soc/spmi] */
static uint32_t build_fdt(const char *bootargs, int with_splash, int splash_ok,
                          int with_spmi, int spmi_ok, int with_initrd,
                          int dup_chosen)
{
  memset(g_fdt, 0, sizeof(g_fdt));
  g_stru = 56u; g_stru_len = 0u; g_str_len = 0u;

  emit_begin("");
  if (dup_chosen) emit_begin("chosen");
  emit_begin("chosen");
  if (bootargs) emit_prop_str("bootargs", bootargs);
  if (with_initrd) {
    uint8_t v[8];
    w64be(v, 0x90000000ull); emit_prop("linux,initrd-start", v, 8);
    w64be(v, 0x91000000ull); emit_prop("linux,initrd-end", v, 8);
  }
  emit_end();
  if (dup_chosen) emit_end();
  if (with_splash) {
    emit_begin("reserved-memory");
    emit_begin("splash_region");
    uint8_t reg[16];
    w64be(reg, splash_ok ? 0xD5100000ull : 0xFC800000ull);
    w64be(reg + 8, splash_ok ? 0x2B00000ull : 0x2B00000ull);
    emit_prop("reg", reg, 16);
    emit_end();
    emit_end();
  }
  if (with_spmi) {
    emit_begin("soc");
    emit_begin("qcom,spmi@c42d000");
    {
      uint8_t reg[80];
      static const uint32_t exp[10] = {
        0x0C42D000u, 0x00004000u, 0x0C400000u, 0x00003000u,
        0x0C500000u, 0x00400000u, 0x0C440000u, 0x00080000u,
        0x0C4C0000u, 0x00010000u
      };
      if (spmi_ok) {
        for (unsigned i = 0; i < 10; ++i) w32be(reg + 4 * i, exp[i]);
      } else { /* 第二段范围改坏 */
        for (unsigned i = 0; i < 10; ++i) w32be(reg + 4 * i, exp[i]);
        w32be(reg + 3 * 4, 0x00003001u);
      }
      emit_prop("reg", reg, 80);
      uint8_t z4[4] = {0};
      emit_prop("qcom,ee", z4, 4);
      emit_prop("qcom,bus-id", z4, 4);
    }
    emit_end();
    emit_end();
  }
  emit_end();
  return finish_fdt();
}

static int t_fdt(void)
{
  ChvFdtResult R;
  uint32_t total;

  /* f1: recovery 直通 */
  total = build_fdt("rootwait ro bootmonitor.bootmode=recovery video=vfb:640x400,bpp=32,memsize=3072000",
                    1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_STOCK);
  CHECK(R.Proofs == (CHV_PROOF_FB | CHV_PROOF_KEYS));
  PASS("fdt-stock-recovery");

  /* f2: 充电直通 */
  total = build_fdt("bootmonitor.bootmode=poweroff_cg", 1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_STOCK);
  PASS("fdt-stock-charging");

  /* f3: 显式 UEFI 路由 */
  total = build_fdt("sunuefi.boot=uefi", 1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_UEFI);
  PASS("fdt-force-uefi");

  /* f4: stock 优先于显式路由 */
  total = build_fdt("bootmonitor.bootmode=recovery sunuefi.boot=uefi", 1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_STOCK);
  PASS("fdt-stock-priority");

  /* f5: 正常 bootargs（含闲置 video=vfb）→ 无门控 + 双证明 */
  total = build_fdt("video=vfb:640x400,bpp=32,memsize=3072000 loglevel=6", 1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE);
  CHECK(R.Proofs == (CHV_PROOF_FB | CHV_PROOF_KEYS));
  PASS("fdt-normal-both-proofs");

  /* f6: splash_base 不符（piano 常量）→ FB 证明缺失，KEYS 仍在 */
  total = build_fdt("loglevel=6", 1, 0, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE);
  CHECK(R.Proofs == CHV_PROOF_KEYS);
  PASS("fdt-fb-proof-mismatch");

  /* f7: SPMI 段坏 → KEYS 证明缺失，FB 仍在 */
  total = build_fdt("loglevel=6", 1, 1, 1, 0, 0, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Proofs == CHV_PROOF_FB);
  PASS("fdt-keys-proof-mismatch");

  /* f8: 垃圾 magic → 空结果 */
  total = build_fdt("loglevel=6", 1, 1, 1, 1, 0, 0);
  g_fdt[0] = 0x00;
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  PASS("fdt-garbage-magic");

  /* f9: avail 界（totalsize 自报超界）→ 空 */
  total = build_fdt("loglevel=6", 1, 1, 1, 1, 0, 0);
  R = ChvFdtWalk(g_fdt, total - 16u);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  PASS("fdt-avail-bound");

  /* f10: 无 chosen → 无门控 */
  {
    memset(g_fdt, 0, sizeof(g_fdt));
    g_stru = 56u; g_stru_len = 0u; g_str_len = 0u;
    emit_begin("");
    emit_begin("soc");
    emit_end();
    emit_end();
    total = finish_fdt();
  }
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE);
  PASS("fdt-no-chosen");

  /* f11: bootargs 无 NUL 收尾 → 整体非法 */
  {
    memset(g_fdt, 0, sizeof(g_fdt));
    g_stru = 56u; g_stru_len = 0u; g_str_len = 0u;
    emit_begin("");
    emit_begin("chosen");
    {
      const char *a = "loglevel=6";
      emit_prop("bootargs", (const uint8_t *)a, (uint32_t)strlen(a)); /* 无 NUL */
    }
    emit_end();
    emit_end();
    total = finish_fdt();
  }
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  PASS("fdt-bootargs-no-nul");

  /* f12: initrd 采集 */
  total = build_fdt("loglevel=6", 0, 0, 0, 0, 1, 0);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.InitrdStart == 0x90000000ull && R.InitrdBytes == 0x1000000ull);
  PASS("fdt-initrd");

  /* f13: 根后塞未知 token → 非法（builder 外交补丁） */
  total = build_fdt("loglevel=6", 1, 1, 1, 1, 0, 0);
  w32be(g_fdt + g_stru + 8, 6u); /* chosen BEGIN_NODE token 改坏（g_stru+4..+7 = 根名 NUL+pad，非 token）*/
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  PASS("fdt-unknown-token");

  /* f14: 重复 chosen → 门控失效（计数否决） */
  total = build_fdt("loglevel=6", 1, 1, 1, 1, 0, 1);
  R = ChvFdtWalk(g_fdt, total);
  CHECK(R.Gate == CHV_GATE_NONE);
  PASS("fdt-dup-chosen");

  /* f15: NULL/空 DTB → 空结果 */
  R = ChvFdtWalk(NULL, 0);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  R = ChvFdtWalk(g_fdt, 0);
  CHECK(R.Gate == CHV_GATE_NONE && R.Proofs == 0);
  PASS("fdt-null-dtb");

  return 0;
}

int main(void)
{
  if (t_chsb2()) return 1;
  if (t_fdt()) return 1;
  printf("ALL %d PASS\n", g_pass);
  return 0;
}
