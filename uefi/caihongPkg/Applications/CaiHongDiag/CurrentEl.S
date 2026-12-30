//
// caihong CaiHongDiag: AArch64 CurrentEL readout (iter3.55 Path A RPMH probe).
//
// The GCC/TCSR write wall (iter3.47: DXE write -> synchronous abort) is
// hypothesized to be EL1-specific: the Android kernel writes these clock
// registers fine. MRS CurrentEL settles the model -- see [6y] in
// CaiHongDiag.c: DXE=EL1 (raw 0x4) => wall is EL1-NS-specific => Windows
// kernel (EL2) can write GCC => Path B (Windows-side PHY driver) viable;
// DXE=EL2 (raw 0x8) => wall is not EL-based => Path B suspect.
//
// Conventions copied from caihongPkg/Library/PlatformSecLib/AArch64/
// ChProbe.S (same tree, already builds with clang-18 CLANGPDB:
// AsmMacroLib.h + ASM_GLOBAL/ASM_PFX + mrs CurrentEl).
//
#include <AsmMacroLib.h>

ASM_GLOBAL ASM_PFX (CaiHongReadCurrentEl)

.text
.align 2
ASM_PFX (CaiHongReadCurrentEl):
  // CurrentEL[3:2] = current exception level: 0b01=EL1 (raw 0x4),
  // 0b10=EL2 (raw 0x8), 0b11=EL3 (raw 0xC).
  mrs   x0, CurrentEl
  ret
