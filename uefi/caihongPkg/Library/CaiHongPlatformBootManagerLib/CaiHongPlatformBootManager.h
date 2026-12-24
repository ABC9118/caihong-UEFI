/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  caihong 平台启动管理库内部头（R3 批 #102）。
  键回调 ABI 与 Silicium BootManager.h 同形（保持 PriorityBoot/
  AfterConsole 调用点不变）。
**/

#ifndef _CAIHONG_PLATFORM_BOOT_MANAGER_H_
#define _CAIHONG_PLATFORM_BOOT_MANAGER_H_

EFI_STATUS
RegisterKeyCallback (IN EFI_DEVICE_PATH_PROTOCOL *DevicePath);

VOID
UnregisterKeyCallback ();

BOOLEAN
EnterBootManager ();

#endif
