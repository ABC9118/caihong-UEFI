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
  //
  // Bind each argument to the architectural register the SMC ABI prescribes.
  // Plain "+r" operands let the compiler pick any register, which silently
  // breaks the call.
  //
  register UINT64  X0 __asm__ ("x0") = Args[0];
  register UINT64  X1 __asm__ ("x1") = Args[1];
  register UINT64  X2 __asm__ ("x2") = Args[2];
  register UINT64  X3 __asm__ ("x3") = Args[3];
  register UINT64  X4 __asm__ ("x4") = Args[4];
  register UINT64  X5 __asm__ ("x5") = Args[5];
  register UINT64  X6 __asm__ ("x6") = Args[6];
  register UINT64  X7 __asm__ ("x7") = Args[7];

  __asm__ volatile (
    "smc #0"
    : "+r" (X0), "+r" (X1), "+r" (X2), "+r" (X3),
      "+r" (X4), "+r" (X5), "+r" (X6), "+r" (X7)
    :
    : "memory"
    );

  Args[0] = X0;
  Args[1] = X1;
  Args[2] = X2;
  Args[3] = X3;
  Args[4] = X4;
  Args[5] = X5;
  Args[6] = X6;
  Args[7] = X7;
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
  UINT64  SessionId;
  UINTN   Retry;
  UINTN   Retries;

  if (Results == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // Qualcomm SMC64 calls can return early with QCOM_SCM_INTERRUPTED (1).
  // The call is then restarted with x0 = 1 and x6 = the returned session id.
  //
  SessionId = 0;
  Retries   = 0;
  for (Retry = 0; Retry < 200; Retry++) {
    ZeroMem (Args, sizeof (Args));
    Args[0] = (Retry == 0) ? SmcId : 1;
    Args[1] = ParamId;
    for (Index = 0; Index < 4; Index++) {
      if (Parameters != NULL) {
        Args[2 + Index] = Parameters[Index];
      }
    }

    Args[6] = SessionId;

    CaiHongScmSmc (Args);

    if (Args[0] != 1) {
      break;
    }

    SessionId = Args[6];
    Retries++;
    gBS->Stall (100);
  }

  Results[0] = Args[1];
  Results[1] = Args[2];
  Results[2] = Args[3];
  Results[3] = Args[4];

  DEBUG ((
    DEBUG_ERROR,
    "CaiHongScm: sip id=0x%x param=0x%x arg=%lx,%lx,%lx ret=0x%lx res=%lx,%lx,%lx,%lx retries=%lu\n",
    SmcId,
    ParamId,
    (Parameters != NULL) ? Parameters[0] : 0,
    (Parameters != NULL) ? Parameters[1] : 0,
    (Parameters != NULL) ? Parameters[2] : 0,
    Args[0],
    Results[0],
    Results[1],
    Results[2],
    Results[3],
    (UINT64)Retries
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
  DEBUG ((DEBUG_ERROR, "CaiHongScm: ScmSysCall called cmd=%p
", Cmd));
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
  DEBUG ((DEBUG_ERROR, "CaiHongScm: ScmFastCall2 called id=0x%x p0=0x%x p1=0x%x
", Id, Param0, Param1));
  return EFI_UNSUPPORTED;
}

STATIC EFI_STATUS
EFIAPI
CaiHongScmGetVersion (
  IN QCOM_SCM_PROTOCOL  *This,
  IN OUT UINT32         *Version
  )
{
  DEBUG ((DEBUG_ERROR, "CaiHongScm: ScmGetVersion called
"));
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
