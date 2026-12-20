/**
  caihong (SM8650/pineapple) PlatformSecLib - Sec-stage SMMU detach + state stash.

  Skip list = Lanai original {0x1C00,0x1C01,0x1C04,0x1C06}. Why this list is
  correct for SM8650 (evidence 2026-12-20):
    - torvalds/linux arch/arm64/boot/dts/qcom/sm8650.dtsi: mdss_mdp node
      "iommus = <&apps_smmu 0x1c00 0x2>" - 0x1C00 IS the SM8650 display SID.
      The Waipio 0x28xx list transplanted in iter3.28 matches NOTHING on
      pineapple (mainline has no apps_smmu 0x28xx at all) -> MDP lost its
      exemption -> S2CR=FAULT -> ABL display bus error -> watchdog -> DLOAD
      (run#61 crashed straight to 900E). Lanai's first entry hits; the other
      three are harmless misses.
    - upstream Mu-Silicium Platforms/OnePlus/giuliaPkg (same SoC, same vendor)
      binds the shared Lanai instance unchanged.
  iter3.29 reverted the rebind; iter3.30 re-enables OUR instance with the
  proven list plus a post-detach state stash (see below).

  Stash: run#62 proved DXE-stage SMMU MMIO faults (synchronous external abort,
  block unreadable after Sec - clocks gated). So ALL SMMU ground truth is
  captured here at Sec (clocks live, Lanai detach already MMIOs safely) and
  written to the top of the CHDD export region (Display_Reserved 0xD5100000
  + 0x1C00000 = 0xD6D00000, limit 0xC00000; stash sits at the far end where
  the DXE log cursor never reaches). DXE tour prints it as [5c].

  Copyright (c) 2011-2012, ARM Limited. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PlatformSecLib.h>
#include <Library/ArmSmmuDetachLib.h>
#include <Library/IoLib.h>
#include <Library/BaseMemoryLib.h>

#define CH_SMMU_BASE        0x15000000ULL
#define CH_STASH_BASE       0xD6D00000ULL
#define CH_STASH_OFF        (0xC00000 - 0x1000)   // top of export region
#define CH_STASH            (CH_STASH_BASE + CH_STASH_OFF)
#define CH_STASH_MAGIC      0x4D534843ULL         // "CHSM" little-endian

#define CH_SID_UFS          0x60      // sm8650.dtsi: ufshc@1d84000 iommus 0x60
#define CH_SID_MDP          0x1C00    // sm8650.dtsi: mdss_mdp iommus 0x1c00

//
// Snapshot the SMMU stream state the DXE tour can never read itself.
// Layout (all UINT32, offsets from stash base):
//   +0x00 magic, +0x04 version
//   +0x08 pre:  Id0 Id1 Id2 NumSmrg ValidCount S2cr0 S2crUfs S2crMdp
//   +0x28 pre:  ValidSids[16]
//   +0x68 post: ValidCount S2cr0 S2crUfs S2crMdp
//   +0x78 post: ValidSids[16]
//   +0xB8 post: Id0 (re-read sanity)
//
STATIC VOID ChStashPut (IN UINTN Off, IN UINT32 Val)
{
  MmioWrite32 ((UINTN)(CH_STASH + Off), Val);
}

STATIC UINT32 ChS2crForSid (IN UINT16 Sid)
{
  UINT32 NumSmrg = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF;
  UINT32 i;
  if (NumSmrg > 1024) { NumSmrg = 1024; }
  for (i = 0; i < NumSmrg; i++) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x800 + (i << 2)));
    if ((Smr & (1U << 31)) == 0) { continue; }
    if (((Smr >> 16) & 0xFFFF) == 0 && (Smr & 0xFFFF) == (UINT32)Sid) {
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
  // Lanai-proven SM8650 display skip list (see header comment).
  CONST UINT16 MdpStreams[] = { 0x1C00, 0x1C01, 0x1C04, 0x1C06 };

  // ---- pre-detach snapshot ----
  ChStashPut (0x00, (UINT32)CH_STASH_MAGIC);
  ChStashPut (0x04, 1);
  ChStashPut (0x08, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));  // ID0
  ChStashPut (0x0C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x24)));  // ID1
  ChStashPut (0x10, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x28)));  // ID2
  ChStashPut (0x14, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)) & 0xFF);
  ChStashPut (0x18, ChCountValidSmrs ());
  ChStashPut (0x1C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00))); // S2CR[0]
  ChStashPut (0x20, ChS2crForSid (CH_SID_UFS));
  ChStashPut (0x24, ChS2crForSid (CH_SID_MDP));
  ChStashSids (0x28);

  // ---- detach (identical semantics to the Lanai instance we replace) ----
  ArmSmmuDetach (MdpStreams, ARRAY_SIZE (MdpStreams));

  // ---- post-detach snapshot ----
  ChStashPut (0x68, ChCountValidSmrs ());
  ChStashPut (0x6C, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0xC00)));
  ChStashPut (0x70, ChS2crForSid (CH_SID_UFS));
  ChStashPut (0x74, ChS2crForSid (CH_SID_MDP));
  ChStashSids (0x78);
  ChStashPut (0xB8, MmioRead32 ((UINTN)(CH_SMMU_BASE + 0x20)));
}
