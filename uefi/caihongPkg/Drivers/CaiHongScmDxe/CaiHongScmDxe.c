/** @file
  Minimal QCOM_SCM_PROTOCOL provider for the stock ADSP PIL driver.

  The stock PILDxe from the device firmware reaches TrustZone through
  gQcomScmProtocolGuid. Mu-Silicium only declares the protocol, it ships no
  producer, so the vendor PIL chain could never locate it. This driver
  exposes the protocol with the SIP syscall forwarded to a raw AArch64 SMC
  call (x0 = SmcId, x1 = ParamId, x2..x7 = parameters, results in x1..x4).
  It performs no memory or hardware writes of its own; every effect comes
  from the SMC the caller issues.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Protocol/EFIScm.h>

STATIC
VOID
CaiHongScmSmc (
  IN OUT UINT64  Args[8]
  )
{
  __asm__ volatile (
    "smc #0"
    : "+r" (Args[0]), "+r" (Args[1]), "+r" (Args[2]), "+r" (Args[3]),
      "+r" (Args[4]), "+r" (Args[5]), "+r" (Args[6]), "+r" (Args[7])
    :
    : "memory"
    );
}

STATIC EFI_STATUS
EFIAPI
CaiHongScmSipSysCall (
  IN QCOM_SCM_PROTOCOL  *This,
  IN UINT32             SmcId,
  IN UINT32             ParamId,
  IN UINT64             Parameters[SCM_MAX_NUM_PARAMETERS],
  OUT UINT64            Results[SCM_MAX_NUM_RESULTS]
  )
{
  UINT64  Args[8];
  UINT32  Index;

  if (Results == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (Args, sizeof (Args));
  Args[0] = SmcId;
  Args[1] = ParamId;
  for (Index = 0; Index < 6; Index++) {
    if ((Parameters != NULL) && (Index < SCM_MAX_NUM_PARAMETERS)) {
      Args[2 + Index] = Parameters[Index];
    }
  }

  CaiHongScmSmc (Args);

  Results[0] = Args[1];
  Results[1] = Args[2];
  Results[2] = Args[3];
  Results[3] = Args[4];

  DEBUG ((
    DEBUG_ERROR,
    "CaiHongScm: sip id=0x%x param=0x%x ret=0x%lx res=%lx,%lx,%lx,%lx\n",
    SmcId,
    ParamId,
    Args[0],
    Results[0],
    Results[1],
    Results[2],
    Results[3]
    ));

  return (Args[0] == 0) ? EFI_SUCCESS : EFI_DEVICE_ERROR;
}

STATIC EFI_STATUS
EFIAPI
CaiHongScmSysCall (
  IN QCOM_SCM_PROTOCOL  *This,
  IN OUT CONST VOID     *Cmd
  )
{
  return EFI_UNSUPPORTED;
}

STATIC EFI_STATUS
EFIAPI
CaiHongScmFastCall2 (
  IN QCOM_SCM_PROTOCOL  *This,
  IN UINT32             Id,
  IN UINT32             Param0,
  IN UINT32             Param1
  )
{
  return EFI_UNSUPPORTED;
}

STATIC EFI_STATUS
EFIAPI
CaiHongScmGetVersion (
  IN QCOM_SCM_PROTOCOL  *This,
  IN OUT UINT32         *Version
  )
{
  return EFI_UNSUPPORTED;
}

STATIC QCOM_SCM_PROTOCOL  mCaiHongScmProtocol = {
  QCOM_SCM_PROTOCOL_REVISION,
  CaiHongScmSysCall,       // ScmSysCall
  CaiHongScmFastCall2,     // ScmFastCall2
  CaiHongScmGetVersion,    // ScmGetVersion
  NULL,                    // ScmRegisterCallback
  NULL,                    // ScmSendCommand
  NULL,                    // ScmExitBootServicesHandler
  CaiHongScmSipSysCall,    // ScmSipSysCall
  NULL,                    // ScmDeRegisterCallback
  NULL,                    // ScmGetClientEnv
  NULL                     // ScmQseeSysCall
};

EFI_STATUS
EFIAPI
CaiHongScmInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = gBS->InstallProtocolInterface (
                  &ImageHandle,
                  &gQcomScmProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mCaiHongScmProtocol
                  );
  DEBUG ((DEBUG_ERROR, "CaiHongScm: install QCOM_SCM_PROTOCOL %r\n", Status));
  return Status;
}
