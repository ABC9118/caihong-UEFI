/** @file
  Board-side ADSP PIL entry installed for the BDS application-level path.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef CAIHONG_ADSP_PIL_H_
#define CAIHONG_ADSP_PIL_H_

#include <Uefi.h>

#define CAIHONG_ADSP_PIL_PROTOCOL_REVISION  0x00010000

typedef struct {
  UINT64  Revision;
  EFI_STATUS (EFIAPI *Start) (VOID);
} CAIHONG_ADSP_PIL_PROTOCOL;

extern EFI_GUID  gCaiHongAdspPilProtocolGuid;

#endif
