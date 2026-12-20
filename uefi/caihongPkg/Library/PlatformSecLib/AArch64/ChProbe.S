//
// caihong PlatformSecLib: fault-tolerant MMIO probe (iter3.39).
//
// run#73/#74 both halted in Sec on the first CB0 register read at the same
// PC (0xA710225C), with two different candidate CB0 addresses. A Sec-stage
// synchronous abort is fatal (SecCommonExceptionEntry dead-loops), so one
// wrong address costs a full build+flash round. ChProbeRead32 installs a
// private vector table for the duration of one load; a synchronous exception
// sets ChProbeFault and skips the faulting instruction, after which the
// original VBAR is restored. The caller checks ChProbeFault.
//
// Copyright (c) 2012-2013, ARM Limited. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
//

#include <AsmMacroLib.h>

ASM_GLOBAL ASM_PFX (ChProbeFault)

.data
.align 3
ASM_PFX (ChProbeFault):
  .long 0

.text
.align 11
ASM_PFX (ChProbeVectors):
  // 16 vectors x 0x80. Only synchronous entries are handled; everything
  // else just returns (eret) unchanged.
  .macro ventry handler
  .align 7
  \handler
  .endm

  .macro sync_handler
  mrs   x1, CurrentEl
  cmp   x1, #0x8                    // EL2?
  b.eq  1f
  mrs   x3, elr_el1
  add   x3, x3, #4                  // skip the faulting load
  msr   elr_el1, x3
  b     2f
1:mrs   x3, elr_el2
  add   x3, x3, #4
  msr   elr_el2, x3
2:adr   x1, ASM_PFX (ChProbeFault)
  mov   w2, #1
  str   w2, [x1]
  eret
  .endm

  .macro nop_handler
  nop
  eret
  .endm

  ventry sync_handler               // 0x000 CUR_SP0_SYNC
  ventry nop_handler                // 0x080 CUR_SP0_IRQ
  ventry nop_handler                // 0x100 CUR_SP0_FIQ
  ventry nop_handler                // 0x180 CUR_SP0_SERR
  ventry sync_handler               // 0x200 CUR_SPX_SYNC
  ventry nop_handler                // 0x280 CUR_SPX_IRQ
  ventry nop_handler                // 0x300 CUR_SPX_FIQ
  ventry nop_handler                // 0x380 CUR_SPX_SERR
  ventry sync_handler               // 0x400 LOW_A64_SYNC
  ventry nop_handler                // 0x480 LOW_A64_IRQ
  ventry nop_handler                // 0x500 LOW_A64_FIQ
  ventry nop_handler                // 0x580 LOW_A64_SERR
  ventry nop_handler                // 0x600 LOW_A32_SYNC
  ventry nop_handler                // 0x680 LOW_A32_IRQ
  ventry nop_handler                // 0x700 LOW_A32_FIQ
  ventry nop_handler                // 0x780 LOW_A32_SERR

//
// UINT32 ChProbeRead32 (IN UINTN Address);
//   Returns *(UINT32 *)Address, or 0xFFFFFFFF if the access faulted
//   (ChProbeFault is set to 1 in that case; cleared at the next call).
//   Clobbers x1-x3, x9-x10 (all caller-saved temporary registers).
//
ASM_FUNC (ChProbeRead32)
  stp   x29, x30, [sp, #-32]!
  mov   x29, sp
  adr   x1, ASM_PFX (ChProbeFault)
  str   wzr, [x1]                   // clear the fault flag
  mrs   x10, CurrentEl
  cmp   x10, #0x8                   // EL2?
  b.eq  1f
  mrs   x9, vbar_el1
  b     2f
1:mrs   x9, vbar_el2
2:str   x9, [sp, #16]
  adr   x9, ASM_PFX (ChProbeVectors)
  mrs   x10, CurrentEl
  cmp   x10, #0x8
  b.eq  6f
  msr   vbar_el1, x9
  b     7f
6:msr   vbar_el2, x9
7:isb
  ldr   w0, [x0]
  adr   x1, ASM_PFX (ChProbeFault)
  ldr   w2, [x1]
  cmp   w2, #0
  b.eq  3f
  mov   w0, #0xFFFFFFFF
3:ldr   x9, [sp, #16]
  mrs   x10, CurrentEl
  cmp   x10, #0x8
  b.eq  4f
  msr   vbar_el1, x9
  b     5f
4:msr   vbar_el2, x9
5:isb
  ldp   x29, x30, [sp], #32
  ret
