/** @file
  caihong no-op RfsProtectionLib. Silences the every-boot
  "PrepareRfsProtection: Failed to Locate SCM Protocol!" noise from the Qcom lib
  (modem/MPSS EFS sharing is not used on caihong).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Library/BaseLib.h>

EFI_STATUS
EFIAPI
ProtectRfsSharedArea (
  VOID
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
PrepareRfsProtection (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable
  )
{
  return EFI_SUCCESS;
}
