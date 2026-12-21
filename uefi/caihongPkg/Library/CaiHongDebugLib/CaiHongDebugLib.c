/**
  Copyright (c) 2026, caihong-woa project. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

  CaiHongDebugLib - a DebugLib instance that mirrors all DebugPrint/DebugAssert output
  into a fixed RAM ring so the boot console can be read over adb (ESP \caihong-log.txt)
  instead of photographed. Replaces Mu-Silicium's BaseDebugLibSerialPort (which only
  writes to the debug UART qup_uart@89c000 and retains nothing in RAM).

  Ring lives at Log_Buffer 0xA7605000/0x8000 (MemoryMapLib: RtData WRITE_BACK, mapped
  from SEC alongside MMU_PageTables@0xA7602000, so safe to touch in every phase).
  Self-initialising: first call sets magic; later calls append with wraparound.
  The diag app reads this ring (magic CHLB) and flushes it to ESP.

  Design notes: buffer-only (we do not use the UART); append is a bounded memcpy;
  DebugAssert logs and returns (the ASSERT() macro's own halt behaviour is unchanged).
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/PcdLib.h>
#include <Pcd/Debug.h>

#define CHDBG_BASE   0xA7605000ULL
#define CHDBG_SIZE   0x00008000U
#define CHDBG_HDRSZ  16U
#define CHDBG_MAGIC  0x43484C42U   // "CHLB"

typedef struct {
  UINT32  Magic;
  UINT32  Head;    // next write offset within data area
  UINT32  Total;   // monotonic bytes produced (for readers)
  UINT32  Size;    // data area size
} CHDBG_HDR;

STATIC
VOID
ChDbgAppend (
  IN CONST CHAR8  *Buf,
  IN UINTN         Len
  )
{
  volatile CHDBG_HDR  *H = (volatile CHDBG_HDR *)(UINTN)CHDBG_BASE;
  UINT8               *Data = (UINT8 *)(UINTN)(CHDBG_BASE + CHDBG_HDRSZ);
  UINT32               Size, Head, i;

  if (H->Magic != CHDBG_MAGIC) {
    // not initialised yet (or region held stale data): init once.
    if (H->Magic != CHDBG_MAGIC) {
      H->Magic = CHDBG_MAGIC;
      H->Head  = 0;
      H->Total = 0;
      H->Size  = CHDBG_SIZE - CHDBG_HDRSZ;
    }
  }
  Size = H->Size;
  if (Size == 0 || Size > (CHDBG_SIZE - CHDBG_HDRSZ)) {
    return;   // corrupt header; drop
  }
  Head = H->Head;
  for (i = 0; i < Len; i++) {
    Data[Head] = (UINT8)Buf[i];
    Head = (Head + 1) % Size;
  }
  H->Head  = Head;
  H->Total = H->Total + (UINT32)Len;
}

BOOLEAN
EFIAPI
DebugPrintLevelEnabled (
  IN CONST UINTN  ErrorLevel
  )
{
  return (BOOLEAN) ((ErrorLevel & PcdGet32 (PcdDebugPrintErrorLevel)) != 0);
}

VOID
EFIAPI
DebugPrintMarker (
  VOID
  )
{
}

EFI_STATUS
EFIAPI
DebugPrint (
  IN  UINTN        ErrorLevel,
  IN  CONST CHAR8  *Format,
  ...
  )
{
  VA_LIST  Marker;
  CHAR8    Line[512];
  UINTN    Len;

  if ((ErrorLevel & PcdGet32 (PcdDebugPrintErrorLevel)) == 0) {
    return EFI_SUCCESS;
  }
  VA_START (Marker, Format);
  Len = AsciiVSNPrintf (Line, sizeof (Line) - 2, Format, Marker);
  VA_END (Marker);
  if (Len > sizeof (Line) - 2) {
    Len = sizeof (Line) - 2;
  }
  Line[Len++] = '\n';
  Line[Len]   = '\0';
  ChDbgAppend (Line, Len);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DebugAssert (
  IN CONST CHAR8  *FileName,
  IN UINTN         LineNumber,
  IN CONST CHAR8  *Description
  )
{
  CHAR8  Line[256];
  AsciiSPrint (Line, sizeof (Line), "ASSERT %a(%d): %a\n", FileName, (UINT32)LineNumber, Description);
  ChDbgAppend (Line, AsciiStrLen (Line));
  return EFI_SUCCESS;
}
