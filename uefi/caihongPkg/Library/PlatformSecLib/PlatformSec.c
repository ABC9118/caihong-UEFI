/**
  caihong (SM8650/pineapple) PlatformSecLib - Sec-stage SMMU detach.

  上游 LanaiPkg 实例（我们此前经 LanaiPkg.dsc.inc 绑定）的 MDP 跳过表是
  SM8350 的 0x1Cxx 流——对 SM8650 无效，等于把显示流也一起 detach（run#59
  蓝屏前花屏的候选根因）。本实例照抄同 SoC 代际的 Waipio/Palima 板级配方：
  MDP 流 {0x2800,0x2801,0x2803,0x2804,0x2C01} 保持 attach（splash 续绘），
  其余全部 detach → UFS 等外设 identity DMA。

  Copyright (c) 2011-2012, ARM Limited. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PlatformSecLib.h>
#include <Library/ArmSmmuDetachLib.h>

VOID
PlatformInitialize ()
{
  // SM8650 MDP SIDs (Waipio/Palima same-SoC recipe; pineapple DT display
  // iommus use 0x28xx stream ids)
  CONST UINT16 MdpStreams[] = { 0x2800, 0x2801, 0x2803, 0x2804, 0x2C01 };

  // Detach IOMMU Domains
  ArmSmmuDetach (MdpStreams, ARRAY_SIZE (MdpStreams));
}
