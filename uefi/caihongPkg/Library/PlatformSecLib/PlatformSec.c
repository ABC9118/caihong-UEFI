/**
  caihong (SM8650/pineapple) PlatformSecLib - Sec-stage SMMU detach + state stash.

  EVOLUTION (live-photo verdicts):
    iter3.30/3.31: Lanai-proven skip list {0x1C00,0x1C01,0x1C04,0x1C06} +
      ArmSmmuDetach + stash. run#67 [5c] verdict: PRE 6 valid SMRs (UFS 0x60
      ATTACHED in ABL, S2 translation via ABL page tables); POST detach
      validSMRs=1 (only MDP kept), S2CR[0]=0x00020000 (FAULT) - yet FAT
      still mounts (UFS identity works) and bootmgr's wim read above 4GB
      Check Conditions. The >4GB failure is NOT the unmatched-default:
      it is the UFS NoC path being 32-bit (giulia's whole map lives below
      4GB for exactly this reason; their PE boots to cmd).
    iter3.32: unconditional full bypass (S2CR[0]=BYPASS + clear ALL SMR
      valid bits). run#68: 900E DLOAD immediately.
    iter3.33: surgical per-stream bypass (each non-display stream keeps its
      SMR, own S2CR rewritten to BYPASS type 1). run#69: 900E during DXE.
      COMMON POISON (now understood): SMMUv2 S2CR TYPE=0b01 is NOT "full
      bypass" - it is "S1 translation enabled, S2 bypass". ABL's CBs are
      S2-only (S1 TTBR/TCR zeroed) -> flipping a live stream to TYPE=1
      makes the SMMU walk a page table at TTBR=0 -> garbage -> fatal bus
      error. Proper bypass needs CBAR=S1_TRANS_S2_BYPASS + S1 stage off +
      TLBI (the DuoWoA recipe) - we do NOT need it: the detach path
      (S2CR=FAULT + SMR invalidation + CB free) leaves the stream
      unmatched, and on this SMMU-500 unmatched streams are hardware
      bypassed (run#67 FAT mount proves it).

  iter3.34 (this file): REVERT Sec to the run#67-surviving semantics -
    ArmSmmuDetach with the Lanai skip list, NOTHING else (no S2CR[0]
    write, no SMR clear). The >4GB fix lives in MemoryMapLib instead:
    OS_HighMem_* rows Conv -> Reserv so bootmgr's ramdisk lands below 4GB
    where the UFS NoC path can reach it.

  iter3.40: probe-only round (no behaviour change to the detach). run#77
    proved the ID1-derived CB base 0x15080000 readable (MAP=0x90, 1stFAULT=0xFF)
    but CB0 CR=0x0A5F00E0 (M=0), TCR=0, TTBR0=0 -> no table pointer there, L1
    walk skipped (the L1 rows printed in run#77 were stale RAM, now zeroed).
    This round dumps SMR[0..15]/S2CR[0..15] raw, the first four 0x1000 blocks
    of the CB region, and scans every bank (CR.M and TTBR0) to locate the bank
    that really backs the UFS stream before any S2 table patch is attempted.

  Stash: DXE cannot read SMMU MMIO (clocks gated post-Sec, run#62 proved
  synchronous external abort), so all ground truth is captured here and
  written to the UEFI_Log row (0x81CE4000 + 0x8000 = 0x81CEC000, Reserv,
  never wiped - iter3.30's Display_Reserved stash was ZeroMem'd by Sec's
  ClearFrameBuffer). DXE tour prints it as [5c].

  Copyright (c) 2011-2012, ARM Limited. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PlatformSecLib.h>
#include <Library/ArmSmmuDetachLib.h>
#include <Library/IoLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>

#define CH_SMMU_BASE        0x15000000ULL
// iter3.39 修正（run#74 裁决：CB0=0x15100000 仍在同一 PC 0xA710225C
//   异常 => 0x8000/0x100000 两个候选都不通）。上游 arm-smmu.c 的 CB 基址
//   不是 DT reg 大小，而是 ID1 硬件寄存器派生：pgshift = ID1.PAGESIZE
//   (bit31) ? 16 : 12；size = 1 << (NUMPAGENDXB[30:28] + 1)；CB(n) =
//   base + (size << pgshift) + n * (1 << pgshift)。DT reg 大小对不上只
//   dev_warn。故改为运行时按 ID1 计算，且全部 CB 读走 ChProbeRead32
//   （带异常恢复），再扫描候选偏移记录可响应位图。
#define CH_SMMU_ID1         (CH_SMMU_BASE + 0x24)
#define CH_STASH_BASE       0x81CE4000ULL   // UEFI_Log row (Reserv, never wiped)
#define CH_STASH_OFF        0x8000          // top half of the 64KB row (CHLG uses base)
#define CH_STASH            (CH_STASH_BASE + CH_STASH_OFF)
#define CH_STASH_MAGIC      0x4D534843ULL   // "CHSM" little-endian

#define CH_SID_UFS          0x60      // sm8650.dtsi: ufshc@1d84000 iommus 0x60
#define CH_SID_MDP          0x1C00    // sm8650.dtsi: mdss_mdp iommus 0x1c00 0x2
#define CH_SID_SD           0x540     // sdhc_2
#define CH_SID_USB          0x40      // usb@a600000
#define CH_SID_CAM          0x800     // camss (mask 0x20)
#define CH_SID_X480         0x480     // sixth PRE SID (video/ISP family)

STATIC VOID ChStashPut (IN UINTN Off, IN UINT32 Val)
{
  MmioWrite32 ((UINTN)(CH_STASH + Off), Val);
}

// AArch64/ChProbe.S: MMIO read that survives a synchronous abort.
extern UINT32 ChProbeRead32 (IN UINTN Address);

// S2CR entry for the SMR whose stream matches Sid (mask-aware).
STATIC UINT32 ChS2crForSid (IN UINT16 Sid)
{
  UINT32 NumSmrg = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF;
  UINT32 i;
  if (NumSmrg > 1024) { NumSmrg = 1024; }
  for (i = 0; i < NumSmrg; i++) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (i << 2)));
    UINT32 Mask;
    if ((Smr & (1U << 31)) == 0) { continue; }
    Mask = (Smr >> 16) & 0xFFFF;
    if ((Sid & ~Mask) == ((Smr & 0xFFFF) & ~Mask)) {
      return MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00 + (i << 2)));
    }
  }
  return 0xFFFFFFFF;
}

STATIC UINT32 ChCountValidSmrs (VOID)
{
  UINT32 NumSmrg = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF;
  UINT32 i, Valid = 0;
  if (NumSmrg > 1024) { NumSmrg = 1024; }
  for (i = 0; i < NumSmrg; i++) {
    if ((MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (i << 2))) & (1U << 31)) != 0) {
      Valid++;
    }
  }
  return Valid;
}

STATIC VOID ChStashSids (IN UINTN Off)
{
  UINT32 NumSmrg = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF;
  UINT32 i, n = 0;
  if (NumSmrg > 1024) { NumSmrg = 1024; }
  for (i = 0; i < NumSmrg && n < 16; i++) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (i << 2)));
    if ((Smr & (1U << 31)) != 0) {
      ChStashPut (Off + (n << 2), Smr & 0xFFFF);
      n++;
    }
  }
  while (n < 16) { ChStashPut (Off + (n << 2), 0xFFFFFFFF); n++; }
}

// iter3.78: sheng SetupPcie0SmmuCoherentIdentity 移植（SM8550 DXE 驱动，
// g735_smmu_identity 真机验证配方，Windows 侧 WiFi/PCIe 靠它跑通）。
// #127 证据链：UFS SMR 保留后 900E 快崩变干净 0xED/STATUS_UNRECOGNIZED_VOLUME
// （=I/O 完成但 NTFS 看到坏数据）——保留的 ABL CB 是 M=0/TTBR=0 空壳，UFS
// 流量没有一致属性。本函数把 UFS SID 0x60 重绑到专用 inactive CB：
//   SCTLR=0 -> CBA2R=1 -> CBAR=0x0001F300（S1+S2 bypass + MEMATTR WB-RWA）
//   -> TCR2=0x60 -> TTBR0/1=0 -> TCR=0x80A000A0 -> CONTEXTIDR/MAIR=0
//   -> SCTLR=0x0A5F00E0（coherent M=0 override）-> S2CR[slot]=Cb
//   -> 全局 TLBGSYNC(0x70 触发/0x74 轮询)。最后 CR0 |= EN|CA|UAC(0x31)：
//   CA(bit4)=bypass 流 Normal-WB 一致、UAC(bit5)=未匹配流旁路而非终止
//   （USB/SD/CAM 拆掉的流靠它继续活）。全程 Sec 时点（SMMU 可读已证）。
STATIC VOID
ChUfsCoherentIdentity (VOID)
{
  UINT32  Flags = 0;
  UINT32  Id0, Id1, SmrCount, Banks, PageSize, Pages, Cb, Slot, I, V;
  UINTN   CbAddr;
  BOOLEAN SmrNew = FALSE;

  ChStashPut (0x400, 0); ChStashPut (0x404, 0); ChStashPut (0x408, 0);
  ChStashPut (0x40C, 0); ChStashPut (0x410, 0); ChStashPut (0x414, 0);
  ChStashPut (0x418, 0);

  Id0 = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20));
  Id1 = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x24));
  SmrCount = Id0 & 0xFF;
  Banks    = Id1 & 0xFF;
  PageSize = (Id1 & (1U << 31)) ? 0x10000U : 0x1000U;
  Pages    = 1U << (((Id1 >> 28) & 7U) + 1U);
  if ((SmrCount == 0) || (SmrCount > 1024) || (Banks < 4) || (Banks > 128)) {
    ChStashPut (0x418, Flags);
    return;
  }

  // UFS 现有 SMR 槽（mask-aware）；没有则占一个 invalid 槽重建
  Slot = 0xFFFFFFFFU;
  for (I = 0; I < SmrCount; I++) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (I << 2)));
    UINT32 Mask;
    if ((Smr & (1U << 31)) == 0) { continue; }
    Mask = (Smr >> 16) & 0xFFFF;
    if (((CH_SID_UFS & ~Mask) & 0xFFFF) == ((Smr & 0xFFFF) & ~Mask)) {
      Slot = I;
      break;
    }
  }
  if (Slot == 0xFFFFFFFFU) {
    for (I = 0; I < SmrCount; I++) {
      if ((MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (I << 2))) & (1U << 31)) == 0) {
        Slot   = I;
        SmrNew = TRUE;
        break;
      }
    }
  }
  if (Slot == 0xFFFFFFFFU) {
    ChStashPut (0x418, Flags);
    return;
  }
  Flags |= 2;

  // inactive CB（sheng 判据全等）
  Cb = 0xFFFFFFFFU;
  for (I = 1; I < Banks; I++) {
    CbAddr = (UINTN)(CH_SMMU_BASE + (UINTN)(Pages + I) * PageSize);
    V = ChProbeRead32 (CbAddr);
    if ((V == 0xFFFFFFFFU) || ((V & 0x61U) != 0)) { continue; }
    if (ChProbeRead32 (CbAddr + 0x04) != 3U) { continue; }
    if (ChProbeRead32 (CbAddr + 0x58) != 0U) { continue; }
    if (ChProbeRead32 ((UINTN)(CH_SMMU_BASE + PageSize + 4U * I)) != 0U) { continue; }
    if (ChProbeRead32 ((UINTN)(CH_SMMU_BASE + PageSize + 0x800U + 4U * I)) != 0U) { continue; }
    Cb = I;
    break;
  }
  if (Cb == 0xFFFFFFFFU) {
    ChStashPut (0x418, Flags);
    return;
  }
  Flags |= 1;

  CbAddr = (UINTN)(CH_SMMU_BASE + (UINTN)(Pages + Cb) * PageSize);
  MmioWrite32 (CbAddr + 0x00U, 0U);
  // iter3.79 关键修正：ACTLR = 0x23 = CPTABLE_REFILL_EN(bit0)|PAGEABLE_REFILL_EN
  //   (bit1)|**ACPDCOHERENT(bit5)** —— QCOM SMMU-500 的设备侧一致性开关在 CB
  //   ACTLR bit5（Linux qcom_iommu.c 每个域都置位；Android UFS IO coherent 的
  //   真因）。sheng 的 "ACTLR==3 never modified" 判据只适用于他们的 PCIe/WiFi
  //   流；#128 实证：CB6 全套 sheng 寄存器配好、S2CR 绑定成功（COH 行
  //   flags=0xF S2CR=0x6），Windows 仍 0xED —— 缺的就是这一位（固件驱动自带
  //   cache 维护所以无感，Windows storufs 假定平台一致）。
  MmioWrite32 (CbAddr + 0x04U, 0x00000023U);                                    // ACTLR: refill|ACPDCOHERENT
  MmioWrite32 ((UINTN)(CH_SMMU_BASE + PageSize + 0x800U + 4U * Cb), 1U);
  MmioWrite32 ((UINTN)(CH_SMMU_BASE + PageSize + 4U * Cb), 0x0001F300U);
  MmioWrite32 (CbAddr + 0x10U, 0x00000060U);
  MmioWrite32 (CbAddr + 0x20U, 0U);
  MmioWrite32 (CbAddr + 0x24U, 0U);
  MmioWrite32 (CbAddr + 0x28U, 0U);
  MmioWrite32 (CbAddr + 0x2CU, 0U);
  MmioWrite32 (CbAddr + 0x30U, 0x80A000A0U);
  MmioWrite32 (CbAddr + 0x34U, 0U);
  MmioWrite32 (CbAddr + 0x38U, 0U);
  MmioWrite32 (CbAddr + 0x3CU, 0U);
  MemoryFence ();
  MmioWrite32 (CbAddr + 0x00U, 0x0A5F00E0U);
  MemoryFence ();
  MmioWrite32 ((UINTN)(CH_SMMU_BASE + 0xC00 + (Slot << 2)), Cb);
  MemoryFence ();
  if (SmrNew) {
    MmioWrite32 ((UINTN)(CH_SMMU_BASE + 0x800 + (Slot << 2)), 0x80000000U | CH_SID_UFS);
    MemoryFence ();
    Flags |= 16;
  }

  // 全局 TLBGSYNC
  MmioWrite32 ((UINTN)(CH_SMMU_BASE + 0x70U), 0U);
  for (I = 0; I < 100000U; I++) {
    if ((MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x74U)) & 1U) == 0U) { break; }
  }
  Flags |= 4;

  // CR0（base+0x00）：iter3.79 撤销 EN|CA|UAC 写——#128 实证 CR0pre==CR0post
  //   （bit0 CLIENTPD 等为 RO，写被硬件忽略），且 Linux 权威布局里根本没有
  //   我以为的 EN/CA 位。只留观测。
  V = MmioRead32 ((UINTN)CH_SMMU_BASE);
  ChStashPut (0x400, V);
  ChStashPut (0x404, V);
  ChStashPut (0x408, Cb);
  ChStashPut (0x40C, Slot | (SmrNew ? 0x10000U : 0U));
  ChStashPut (0x410, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00 + (Slot << 2))));
  ChStashPut (0x414, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x48)));
  ChStashPut (0x418, Flags);
}

VOID
PlatformInitialize (VOID)
{
  // iter3.34: revert to the run#67-surviving detach. Lanai-proven skip
  // list; no S2CR[0] write, no SMR clearing, no per-stream bypass (see
  // header for why TYPE=1 kills this SMMU).
  // iter3.76: +0x0060 (UFS) —— sheng SkipStreams 实测配方（其 Sec 明文把 0x0060
  //   UFS Storage 列入 skip：让 UFS 流留在 ABL 建好的 CB 上=一致点 TBU 在路，
  //   run#67 PRE 实证本机 ABL 交接时 UFS 0x60 ATTACHED）。#126 证据链：高段已藏
  //   （DMA 全 <4GB）后仍 "转圈 2 秒→灰屏→900E DLOAD"=快速数据损坏崩溃形态，
  //   非超时——正是我们把 UFS 拆成 unmatched 裸旁路（非 coherent）的后果。
  //   显示流名单保持 Lanai 验证版（不抄 sheng 的 0x1C03/0x2801/0x2C01 差异项）。
  CONST UINT16 MdpStreams[] = { 0x1C00, 0x1C01, 0x1C04, 0x1C06, 0x0060 };

  // ---- pre snapshot (ABL state) ----
  ChStashPut (0x00, (UINT32)CH_STASH_MAGIC);
  ChStashPut (0x04, 2);   // stash layout v2 (+0xC0 block)
  ChStashPut (0x08, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));  // ID0
  ChStashPut (0x0C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x24)));  // ID1
  ChStashPut (0x10, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x28)));  // ID2
  ChStashPut (0x14, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF);
  ChStashPut (0x18, ChCountValidSmrs ());
  ChStashPut (0x1C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00))); // S2CR[0]
  ChStashPut (0x20, ChS2crForSid (CH_SID_UFS));
  ChStashPut (0x24, ChS2crForSid (CH_SID_MDP));
  ChStashSids (0x28);

  // iter3.37 探针：ABL 的 UFS context bank（S2CR[0]=0 → CB0）配置 + L1 页表
  //   走查——为 iter3.40（给 ABL L1 表打 >4GB identity 1GB-block 补丁）取证。
  //   stash v3：+0xE0 CR / +0xE4 TCR / +0xE8 TTBR0(64bit lo/hi) /
  //   +0x100 L1 entries 0..63（各 8B，lo/hi 分存）/ +0xDC 标记：
  //   bit0=CR 读到、bit1=TCR 读到、bit2=TTBR0lo 读到、bit3=TTBR0hi 读到、
  //   bit4=L1 sanity 过、bit5=L1 walk 完成。
  //   iter3.39：CB 基址按 ID1 派生；CB 读全部走 ChProbeRead32（异常时返回
  //   0xFFFFFFFF 并置位，不再拖死 Sec）；+0xF0 实际使用的 CB0 基址 /
  //   +0xF4 首个故障寄存器（0=CR 1=TCR 2=TTBR0lo 3=TTBR0hi 0xFF=无）/
  //   +0xF8 候选偏移可响应位图（bit i = 候选 i 的 CR 可读）。
  //   iter3.40（run#77 裁决：CB0off=0x80000 双证可读，但 CR=0x0A5F00E0 的 M=0、
  //   TCR=0、TTBR0=0 → 该 bank 无页表指针，L1 走查被跳过，打印的 L1 行只是
  //   stash 残留内存）。新增 stash v4（+0x300 起）：
  //   +0x300 SMR[0..15] 原值 / +0x340 S2CR[0..15] 原值（确认 UFS 真正挂在哪个
  //   SMR/CB）；+0x380 前 4 个 0x1000 块各 {CR,TCR,TTBR0lo,TTBR0hi}（判断
  //   0x80000 是否 CB0 还是 TCU/PMU 之类的头块）；+0x3C0 扫 NumCB 个 bank 的
  //   M=1 位图（3 字）/ +0x3CC TTBR0≠0 位图（3 字）/ +0x3D8 首个 M=1 且
  //   TTBR0≠0 的活跃 bank 索引（无则 FFFFFFFF）/ +0x3DC CR / +0x3E0 TTBR0lo /
  //   +0x3E4 TTBR0hi / +0x3E8 M=1 计数 / +0x3EC TTBR0≠0 计数 / +0x3F0 NumCB。
  //   L1 走查跳过时把 +0x100..+0x2FF 清零，杜绝残留内存被误读为页表项。
  {
    STATIC CONST UINT32 Candidates[6] = { 0x8000, 0x10000, 0x20000, 0x40000, 0x80000, 0x100000 };
    UINT32 Id1 = MmioRead32 ((UINTN)CH_SMMU_ID1);
    UINT32 PgShift = (Id1 & (1U << 31)) ? 16 : 12;
    UINT32 PgSize = 1U << PgShift;
    UINT64 CbOff = (UINT64)PgSize << (((Id1 >> 28) & 7) + 1);
    UINT64 Cb0 = CH_SMMU_BASE + CbOff;
    UINT32 TtbrLo = 0, TtbrHi = 0;
    UINT64 Ttbr;
    UINT32 E, I, V, Map = 0, FirstFault = 0xFF, Derived = 0;
    UINT32 Flags = 0;

    for (I = 0; I < 6; I++) {
      if (ChProbeRead32 ((UINTN)(CH_SMMU_BASE + Candidates[I])) != 0xFFFFFFFFU) {
        Map |= 1U << I;
      }
    }
    if (ChProbeRead32 ((UINTN)Cb0) != 0xFFFFFFFFU) {
      Derived = 1;
      Map |= 1U << 7;
    }
    ChStashPut (0xF8, Map);

    // primary = ID1-derived; fall back to the first responding candidate
    if (!Derived) {
      if (Map == 0) {
        goto DoneProbe;
      }
      for (I = 0; I < 6; I++) {
        if (Map & (1U << I)) {
          Cb0 = CH_SMMU_BASE + Candidates[I];
          break;
        }
      }
    }
    ChStashPut (0xF0, (UINT32)(Cb0 - CH_SMMU_BASE));

    V = ChProbeRead32 ((UINTN)(Cb0 + 0x00));        // CB_CR
    ChStashPut (0xE0, V);
    if (V == 0xFFFFFFFFU) { FirstFault = 0; goto DoneProbe; }
    Flags |= 1;
    V = ChProbeRead32 ((UINTN)(Cb0 + 0x30));        // CB_TCR
    ChStashPut (0xE4, V);
    if (V == 0xFFFFFFFFU) { FirstFault = 1; goto DoneProbe; }
    Flags |= 2;
    TtbrLo = ChProbeRead32 ((UINTN)(Cb0 + 0x20));   // CB_TTBR0 (32-bit reg)
    ChStashPut (0xE8, TtbrLo);
    if (TtbrLo == 0xFFFFFFFFU) { FirstFault = 2; goto DoneProbe; }
    Flags |= 4;
    TtbrHi = ChProbeRead32 ((UINTN)(Cb0 + 0x24));
    ChStashPut (0xEC, TtbrHi);
    if (TtbrHi == 0xFFFFFFFFU) { FirstFault = 3; goto DoneProbe; }
    Flags |= 8;
    Ttbr = ((UINT64)TtbrHi << 32) | (UINT64)TtbrLo;
    {
      // low 7 bits are impl-defined CONFIG; base must be 4KB aligned in DRAM
      UINT64 L1Base = Ttbr & ~0x7FULL;
      if ((L1Base & 0xFFFULL) == 0 &&
          ((L1Base >= 0x80000000ULL && L1Base < 0xD3A00000ULL) ||
           (L1Base >= 0x880000000ULL && L1Base < 0xBFFFFFFFFFULL))) {
        volatile UINT64 *L1 = (volatile UINT64 *)(UINTN)L1Base;
        Flags |= 16;
        for (E = 0; E < 64; E++) {
          UINT64 Entry = L1[E];
          ChStashPut (0x100 + E * 8,     (UINT32)Entry);
          ChStashPut (0x100 + E * 8 + 4, (UINT32)(Entry >> 32));
        }
        Flags |= 32;
      } else {
        // iter3.40: walk skipped - zero the L1 stash slots so stale RAM
        // (run#77 printed leftover ASCII log text) cannot be misread as
        // page-table entries.
        for (E = 0; E < 128; E++) {
          ChStashPut (0x100 + E * 4, 0);
        }
      }
    }
DoneProbe:
    ChStashPut (0xF4, FirstFault);
    ChStashPut (0xDC, Flags);

    // ---- iter3.40: SMR/S2CR raw + CB block dump + bank scan ----
    for (I = 0; I < 16; I++) {
      ChStashPut (0x300 + I * 4, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (I << 2))));
      ChStashPut (0x340 + I * 4, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00 + (I << 2))));
    }
    {
      // first four 0x1000 blocks at the CB region base: CR/TCR/TTBR0lo/hi
      UINT32 B, R;
      STATIC CONST UINT32 Regs[4] = { 0x00, 0x30, 0x20, 0x24 };
      for (B = 0; B < 4; B++) {
        for (R = 0; R < 4; R++) {
          ChStashPut (0x380 + B * 16 + R * 4,
                      ChProbeRead32 ((UINTN)(CH_SMMU_BASE + 0x80000ULL + ((UINT64)B << 12) + Regs[R])));
        }
      }
    }
    {
      UINT32 NumCb = Id1 & 0xFF;
      UINT32 N, Cr, Tlo, MB[3] = { 0, 0, 0 }, TB[3] = { 0, 0, 0 };
      UINT32 MCnt = 0, TCnt = 0, ActIdx = 0xFFFFFFFF, ActCr = 0, ActTlo = 0, ActThi = 0;
      if (NumCb == 0 || NumCb > 96) { NumCb = 71; }
      for (N = 0; N < NumCb; N++) {
        UINT64 Bank = CH_SMMU_BASE + 0x80000ULL + ((UINT64)N << 12);
        Cr = ChProbeRead32 ((UINTN)(Bank + 0x00));
        Tlo = ChProbeRead32 ((UINTN)(Bank + 0x20));
        if (Cr != 0xFFFFFFFFU && (Cr & 1U) != 0) {
          MB[N >> 5] |= 1U << (N & 31);
          MCnt++;
        }
        if (Tlo != 0xFFFFFFFFU && Tlo != 0) {
          TB[N >> 5] |= 1U << (N & 31);
          TCnt++;
        }
        if (ActIdx == 0xFFFFFFFFU && Cr != 0xFFFFFFFFU && (Cr & 1U) != 0 &&
            Tlo != 0xFFFFFFFFU && Tlo != 0) {
          ActIdx = N;
          ActCr = Cr;
          ActTlo = Tlo;
          ActThi = ChProbeRead32 ((UINTN)(Bank + 0x24));
        }
      }
      ChStashPut (0x3C0, MB[0]); ChStashPut (0x3C4, MB[1]); ChStashPut (0x3C8, MB[2]);
      ChStashPut (0x3CC, TB[0]); ChStashPut (0x3D0, TB[1]); ChStashPut (0x3D4, TB[2]);
      ChStashPut (0x3D8, ActIdx);
      ChStashPut (0x3DC, ActCr);
      ChStashPut (0x3E0, ActTlo);
      ChStashPut (0x3E4, ActThi);
      ChStashPut (0x3E8, MCnt);
      ChStashPut (0x3EC, TCnt);
      ChStashPut (0x3F0, NumCb);
    }
  }

  // ---- detach (identical to run#67: FAULT + invalidate non-display,
  //      keep MDP attached, free the rest of the CBs, TLBI) ----
  ArmSmmuDetach (MdpStreams, ARRAY_SIZE (MdpStreams));

  // ---- post snapshot ----
  // iter3.76 起 expect 2+（MDP 组 + UFS 0x60 均保留；#126 时代是 1，UFS 被拆）
  ChStashPut (0x68, ChCountValidSmrs ());
  ChStashPut (0x6C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00)));
  ChStashPut (0x70, ChS2crForSid (CH_SID_UFS));   // iter3.76: 非 FFFFFFFF=UFS SMR 保留（一致性线生效）；仍 FFFFFFFF=skip 语义不符，需查 ArmSmmuDetach 实现
  ChStashPut (0x74, ChS2crForSid (CH_SID_MDP));   // S2 entry kept
  ChStashSids (0x78);
  ChStashPut (0xB8, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));
  // stash v2 additions (+0xC0 block): post S2CR for the other PRE SIDs
  // (all FFFFFFFF after detach - SMRs invalidated) + counters (0 = no
  // per-stream bypass in iter3.34) + S2CR[0] re-read.
  ChStashPut (0xC0, ChS2crForSid (CH_SID_SD));
  ChStashPut (0xC4, ChS2crForSid (CH_SID_USB));
  ChStashPut (0xC8, ChS2crForSid (CH_SID_CAM));
  ChStashPut (0xCC, ChS2crForSid (CH_SID_X480));
  ChStashPut (0xD0, 0);   // Bypassed (iter3.33 counter; unused in 3.34)
  ChStashPut (0xD4, 0);   // Kept     (ditto)
  ChStashPut (0xD8, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00)));

  // ---- iter3.78: UFS coherent identity CB（sheng g735 配方，结果 stash +0x400 块）----
  ChUfsCoherentIdentity ();
}
