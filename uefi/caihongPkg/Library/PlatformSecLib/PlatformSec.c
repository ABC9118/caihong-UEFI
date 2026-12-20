/**
  caihong (SM8650/pineapple) PlatformSecLib - Sec-stage SMMU stream bypass.

  EVOLUTION (live-photo verdicts):
    iter3.30/3.1: Lanai-proven skip list {0x1C00,...} + ArmSmmuDetach + stash.
      run#67 [5c] stash verdict: PRE 6 valid SMRs (UFS 0x60 ATTACHED in ABL
      via S2 translation, IPA-limited); POST detach S2CR[0]=FAULT - the
      unmatched-stream default - so every detached stream (UFS included)
      faults on ANY DMA -> bootmgr ScsiDiskRead10 Check Condition.
    iter3.32: unconditional full bypass (S2CR[0]=BYPASS + clear ALL SMR
      valid bits). run#68: 900E DLOAD - clearing the display stream's SMR
      mid-scan disturbs the MDP (fatal display bus error -> watchdog ->
      dload, armed by Android's qcom_dload_mode).
    iter3.33 (this file): SURGICAL per-stream bypass.
      - NO SMR invalidation, NO S2CR[0] touch, NO CB freeing, no dependence
        on unmatched-stream default semantics.
      - For every valid SMR whose stream is NOT the display family
        (SID 0x1C00 with mask 0x2, i.e. 0x1C00/0x1C01): rewrite ITS OWN
        S2CR entry to BYPASS (type 1). The stream keeps matching its SMR,
        so its DMA is identity regardless of what the unmatched default
        does. Display entry untouched - splash keeps translating.
      - Abandoned CBs keep ABL's page tables; no stream references them
        once their S2CR is BYPASS. Bypass has no TLB involvement.

  Stash: DXE cannot read SMMU MMIO (clocks gated post-Sec, run#62 proved
  synchronous external abort), so all ground truth is captured here and
  written to the UEFI_Log row (0x81CE4000 + 0x8000 = 0x81CEC000, Reserv,
  never wiped - iter3.30's Display_Reserved stash was ZeroMem'd by Sec's
  ClearFrameBuffer). DXE tour prints it as [5c].

  Copyright (c) 2011-2012, ARM Limited. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PlatformSecLib.h>
#include <Library/IoLib.h>
#include <Library/BaseMemoryLib.h>

#define CH_SMMU_BASE        0x15000000ULL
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
  UINT32 NumSmrg = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF;
  UINT32 i, Bypassed = 0, Kept = 0;

  if (NumSmrg > 1024) { NumSmrg = 1024; }

  // ---- pre snapshot (ABL state) ----
  ChStashPut (0x00, (UINT32)CH_STASH_MAGIC);
  ChStashPut (0x04, 2);   // stash layout version (iter3.33: adds +0xC0 block)
  ChStashPut (0x08, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));  // ID0
  ChStashPut (0x0C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x24)));  // ID1
  ChStashPut (0x10, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x28)));  // ID2
  ChStashPut (0x14, NumSmrg);
  ChStashPut (0x18, ChCountValidSmrs ());
  ChStashPut (0x1C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00))); // S2CR[0]
  ChStashPut (0x20, ChS2crForSid (CH_SID_UFS));
  ChStashPut (0x24, ChS2crForSid (CH_SID_MDP));
  ChStashSids (0x28);

  // ---- iter3.33 surgical bypass: rewrite each non-display stream's OWN
  //   S2CR to BYPASS; keep every SMR valid; touch nothing else. ----
  for (i = 0; i < NumSmrg; i++) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (i << 2)));
    UINT32 Sid, Mask;
    BOOLEAN Display;
    if ((Smr & (1U << 31)) == 0) { continue; }
    Sid = Smr & 0xFFFF;
    Mask = (Smr >> 16) & 0xFFFF;
    // display family: SID 0x1C00 with mask 0x2 covers 0x1C00/0x1C01
    Display = ((Sid & ~Mask) == (CH_SID_MDP & ~Mask));
    if (Display) { Kept++; continue; }
    // S2CR: type 1 = BYPASS (bits [17:16]), CBNDX 0
    MmioWrite32 ((UINTN)(CH_SMMU_BASE + 0xC00 + (i << 2)), 1U << 16);
    Bypassed++;
  }

  // ---- post snapshot ----
  ChStashPut (0x68, ChCountValidSmrs ());          // still 6 (nothing invalidated)
  ChStashPut (0x6C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00)));
  ChStashPut (0x70, ChS2crForSid (CH_SID_UFS));
  ChStashPut (0x74, ChS2crForSid (CH_SID_MDP));
  ChStashSids (0x78);
  ChStashPut (0xB8, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));
  // iter3.33 additions (+0xC0 block)
  ChStashPut (0xC0, ChS2crForSid (CH_SID_SD));
  ChStashPut (0xC4, ChS2crForSid (CH_SID_USB));
  ChStashPut (0xC8, ChS2crForSid (CH_SID_CAM));
  ChStashPut (0xCC, ChS2crForSid (CH_SID_X480));
  ChStashPut (0xD0, Bypassed);
  ChStashPut (0xD4, Kept);
  ChStashPut (0xD8, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00))); // S2CR[0] re-read
}
