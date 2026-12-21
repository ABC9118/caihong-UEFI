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
  DebugAssert logs and keeps the standard PcdDebugPropertyMask breakpoint/deadloop
  semantics (same as BaseDebugLibSerialPort).
**/

#include <Base.h>
#include <Library/DebugLib.h>
#include <Library/BaseLib.h>
#include <Library/PrintLib.h>
#include <Library/PcdLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugPrintErrorLevelLib.h>

#define CHDBG_BASE   0xA7605000ULL
#define CHDBG_SIZE   0x00008000U
#define CHDBG_HDRSZ  16U
#define CHDBG_MAGIC  0x43484C42U   // "CHLB"

#define MAX_DEBUG_MESSAGE_LENGTH  0x200

typedef struct {
  UINT32  Magic;
  UINT32  Head;    // next write offset within data area
  UINT32  Total;   // monotonic bytes produced (for readers)
  UINT32  Size;    // data area size
} CHDBG_HDR;

//
// VA_LIST can not initialize to NULL for all compiler, so we use this to
// indicate a null VA_LIST
//
STATIC VA_LIST  mVaListNull;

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
    H->Magic = CHDBG_MAGIC;
    H->Head  = 0;
    H->Total = 0;
    H->Size  = CHDBG_SIZE - CHDBG_HDRSZ;
  }
  Head = H->Head;
  Size = H->Size;
  if (Size == 0 || Size > (CHDBG_SIZE - CHDBG_HDRSZ) || Head >= Size) {
    // corrupt header: reset
    H->Magic = CHDBG_MAGIC;
    H->Head  = 0;
    H->Total = 0;
    H->Size  = Size = CHDBG_SIZE - CHDBG_HDRSZ;
    Head = 0;
  }
  for (i = 0; i < Len; i++) {
    Data[Head] = (UINT8)Buf[i];
    Head = (Head + 1) % Size;
  }
  H->Head  = Head;
  H->Total = H->Total + (UINT32)Len;
}

/**
  Prints a debug message to the debug output device if the specified error level is enabled.

  @param  ErrorLevel  The error level of the debug message.
  @param  Format      Format string for the debug message to print.
  @param  ...         Variable argument list whose contents are accessed
                      based on the format string specified by Format.

**/
VOID
EFIAPI
DebugPrint (
  IN  UINTN        ErrorLevel,
  IN  CONST CHAR8  *Format,
  ...
  )
{
  VA_LIST  Marker;

  VA_START (Marker, Format);
  DebugVPrint (ErrorLevel, Format, Marker);
  VA_END (Marker);
}

/**
  Prints a debug message to the debug output device if the specified
  error level is enabled base on Null-terminated format string and a
  VA_LIST argument list or a BASE_LIST argument list.

**/
VOID
DebugPrintMarker (
  IN  UINTN        ErrorLevel,
  IN  CONST CHAR8  *Format,
  IN  VA_LIST      VaListMarker,
  IN  BASE_LIST    BaseListMarker
  )
{
  CHAR8  Buffer[MAX_DEBUG_MESSAGE_LENGTH];

  if (Format == NULL) {
    return;
  }

  //
  // Check driver debug mask value and global mask
  //
  if ((ErrorLevel & GetDebugPrintErrorLevel ()) == 0) {
    return;
  }

  //
  // Convert the DEBUG() message to an ASCII String
  //
  if (BaseListMarker == NULL) {
    AsciiVSPrint (Buffer, sizeof (Buffer), Format, VaListMarker);
  } else {
    AsciiBSPrint (Buffer, sizeof (Buffer), Format, BaseListMarker);
  }

  //
  // Mirror the print string into the RAM ring (readable via caihong-log.txt)
  //
  ChDbgAppend (Buffer, AsciiStrLen (Buffer));
}

/**
  Prints a debug message to the debug output device if the specified
  error level is enabled.

**/
VOID
EFIAPI
DebugVPrint (
  IN  UINTN        ErrorLevel,
  IN  CONST CHAR8  *Format,
  IN  VA_LIST      VaListMarker
  )
{
  DebugPrintMarker (ErrorLevel, Format, VaListMarker, NULL);
}

/**
  Prints a debug message to the debug output device if the specified
  error level is enabled.
  This function use BASE_LIST which would provide a more compatible
  service than VA_LIST.

**/
VOID
EFIAPI
DebugBPrint (
  IN  UINTN        ErrorLevel,
  IN  CONST CHAR8  *Format,
  IN  BASE_LIST    BaseListMarker
  )
{
  DebugPrintMarker (ErrorLevel, Format, mVaListNull, BaseListMarker);
}

/**
  Prints an assert message containing a filename, line number, and description.

**/
VOID
EFIAPI
DebugAssert (
  IN CONST CHAR8  *FileName,
  IN UINTN         LineNumber,
  IN CONST CHAR8  *Description
  )
{
  CHAR8  Buffer[MAX_DEBUG_MESSAGE_LENGTH];

  //
  // Generate the ASSERT() message in Ascii format
  //
  AsciiSPrint (Buffer, sizeof (Buffer), "ASSERT [%a] %a(%d): %a\n", gEfiCallerBaseName, FileName, (UINT32)LineNumber, Description);

  //
  // Mirror the print string into the RAM ring (readable via caihong-log.txt)
  //
  ChDbgAppend (Buffer, AsciiStrLen (Buffer));

  //
  // Generate a Breakpoint, DeadLoop, or NOP based on PCD settings
  //
  if ((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_ASSERT_BREAKPOINT_ENABLED) != 0) {
    CpuBreakpoint ();
  } else if ((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_ASSERT_DEADLOOP_ENABLED) != 0) {
    CpuDeadLoop ();
  }
}

/**
  Fills a target buffer with PcdDebugClearMemoryValue, and returns the target buffer.

**/
VOID *
EFIAPI
DebugClearMemory (
  OUT VOID  *Buffer,
  IN UINTN  Length
  )
{
  //
  // If Buffer is NULL, then ASSERT().
  //
  ASSERT (Buffer != NULL);

  //
  // SetMem() checks for the the ASSERT() condition on Length and returns Buffer
  //
  return SetMem (Buffer, Length, PcdGet8 (PcdDebugClearMemoryValue));
}

/**
  Returns TRUE if ASSERT() macros are enabled.

**/
BOOLEAN
EFIAPI
DebugAssertEnabled (
  VOID
  )
{
  return (BOOLEAN)((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_DEBUG_ASSERT_ENABLED) != 0);
}

/**
  Returns TRUE if DEBUG() macros are enabled.

**/
BOOLEAN
EFIAPI
DebugPrintEnabled (
  VOID
  )
{
  return (BOOLEAN)((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_DEBUG_PRINT_ENABLED) != 0);
}

/**
  Returns TRUE if DEBUG_CODE() macros are enabled.

**/
BOOLEAN
EFIAPI
DebugCodeEnabled (
  VOID
  )
{
  return (BOOLEAN)((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_DEBUG_CODE_ENABLED) != 0);
}

/**
  Returns TRUE if DEBUG_CLEAR_MEMORY() macro is enabled.

**/
BOOLEAN
EFIAPI
DebugClearMemoryEnabled (
  VOID
  )
{
  return (BOOLEAN)((PcdGet8 (PcdDebugPropertyMask) & DEBUG_PROPERTY_CLEAR_MEMORY_ENABLED) != 0);
}

/**
  Returns TRUE if any one of the bit is set both in ErrorLevel and PcdFixedDebugPrintErrorLevel.

**/
BOOLEAN
EFIAPI
DebugPrintLevelEnabled (
  IN  CONST UINTN  ErrorLevel
  )
{
  return (BOOLEAN)((ErrorLevel & PcdGet32 (PcdFixedDebugPrintErrorLevel)) != 0);
}
