//
// caihong PlatformSecLib assembly hook stub.
// Sec/AArch64/ModuleEntryPoint.S calls PlatformAssemblyInitialize before C
// entry; upstream Lanai instance ships an identical no-op (run#60 link
// failure: rebinding PlatformSecLib without this stub dropped the symbol).
//
// Copyright (c) 2012-2013, ARM Limited. All rights reserved.
// SPDX-License-Identifier: BSD-2-Clause-Patent
//

#include <AsmMacroLib.h>

ASM_FUNC (PlatformAssemblyInitialize)
  // Nothing to do Here.
  ret
