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
#include <Library/BaseMemoryLib.h>

#define CH_SMMU_BASE        0x15000000ULL
// iter3.38 修正（run#73 裁决：PC 0xA710225C 同步外部异常 = 探针首条
//   MmioRead32 即 SLVERR）：CB0 旧值 0x1508000 落在 GR0 全局区内。SMMUv2
//   布局按上游 arm-smmu.c（Linux master 实拉验证）：ARM_SMMU_CB(s,n) =
//   smmu->numpage + n，numpage = reg[0] size 且须 = 2*numcb*0x1000，即 CB
//   区从 reg[0] 结尾才开始。本机 DT apps-smmu@15000000 reg[0] =
//   0x15000000/0x100000 => numcb=128，CB0 = 0x15100000，stride 0x1000。
#define CH_SMMU_CB0         (CH_SMMU_BASE + 0x100000)  // CBn = base + reg0size + n*0x1000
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

VOID
PlatformInitialize (VOID)
{
  // iter3.34: revert to the run#67-surviving detach. Lanai-proven skip
  // list; no S2CR[0] write, no SMR clearing, no per-stream bypass (see
  // header for why TYPE=1 kills this SMMU).
  CONST UINT16 MdpStreams[] = { 0x1C00, 0x1C01, 0x1C04, 0x1C06 };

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
  //   走查——为 iter3.39（给 ABL L1 表打 >4GB identity 1GB-block 补丁）取证。
  //   stash v3：+0xE0 CR / +0xE4 TCR / +0xE8 TTBR0(64bit lo/hi) /
  //   +0x100 L1 entries 0..63（各 8B，lo/hi 分存）/ +0xDC 标记：
  //   bit0=CR 读到、bit1=TTBR 读到、bit2=L1 sanity 过、bit3=L1 walk 完成。
  //   iter3.38 修正：CB0 = 0x15100000（见宏注释）；TTBR0 拆两次 32 位读
  //   （TTBR0 是 32 位寄存器，64 位读跨进 TTBR1 混入高位）；L1 基址 sanity
  //   （4KB 对齐 + DRAM 窗口 0x80000000-0xD3A00000 或 >4GB RAM）。
  {
    UINT32 TtbrLo, TtbrHi;
    UINT64 Ttbr;
    UINT32 E;
    UINT32 Flags = 0;
    ChStashPut (0xE0, MmioRead32 ((UINTN)(CH_SMMU_CB0 + 0x00)));   // CB0_CR
    ChStashPut (0xE4, MmioRead32 ((UINTN)(CH_SMMU_CB0 + 0x30)));   // CB0_TCR
    Flags |= 1;
    TtbrLo = MmioRead32 ((UINTN)(CH_SMMU_CB0 + 0x20));             // CB0_TTBR0
    TtbrHi = MmioRead32 ((UINTN)(CH_SMMU_CB0 + 0x24));
    Ttbr = ((UINT64)TtbrHi << 32) | TtbrLo;
    ChStashPut (0xE8, TtbrLo);
    ChStashPut (0xEC, TtbrHi);
    Flags |= 2;
    {
      UINT64 L1Base = Ttbr & 0xFFFFFFFFFFFFC000ULL;
      BOOLEAN Sane =
        (TtbrLo & 0x3F) == 0 &&
        ((L1Base >= 0x80000000ULL && L1Base < 0xD3A00000ULL) ||
         (L1Base >= 0x880000000ULL && L1Base < 0xBFFFFFFFFFULL));
      if (Sane) {
        volatile UINT64 *L1 = (volatile UINT64 *)(UINTN)L1Base;
        Flags |= 4;
        for (E = 0; E < 64; E++) {
          UINT64 V = L1[E];
          ChStashPut (0x100 + E * 8,     (UINT32)V);
          ChStashPut (0x100 + E * 8 + 4, (UINT32)(V >> 32));
        }
        Flags |= 8;
      }
    }
    ChStashPut (0xDC, Flags);
  }

  // ---- detach (identical to run#67: FAULT + invalidate non-display,
  //      keep MDP attached, free the rest of the CBs, TLBI) ----
  ArmSmmuDetach (MdpStreams, ARRAY_SIZE (MdpStreams));

  // ---- post snapshot ----
  ChStashPut (0x68, ChCountValidSmrs ());   // expect 1 (MDP only)
  ChStashPut (0x6C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00)));
  ChStashPut (0x70, ChS2crForSid (CH_SID_UFS));   // FFFFFFFF (SMR gone)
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
}
