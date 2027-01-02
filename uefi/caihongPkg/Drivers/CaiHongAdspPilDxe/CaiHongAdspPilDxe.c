/** @file
  Start ADSP from the stock split images in the active modem slot.

  The stock PILDxe exported by the device is not reachable with Mu's
  PartitionDxe alone. PILDxe expects one per-partition EFI_PARTITION_ENTRY
  carrying Qualcomm's private FE2555BE protocol, while Mu publishes the GPT
  type GUID on every basic-data partition. This driver installs the private
  entry for the selected modem partition, temporarily hides the other
  basic-data types while PILDxe parses uefipil.cfg, and always restores them.
  It never writes the disk or the GPT.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Pi/PiFirmwareFile.h>
#include <Guid/EventGroup.h>
#include <Protocol/EFIScm.h>
#include <Protocol/FirmwareVolume2.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/SimpleFileSystem.h>

#include "../../Include/CaiHongAdspPil.h"

#define CAIHONG_ABL_PRIORITY_MASK  (0x03ULL << 48)
#define CAIHONG_ABL_ACTIVE_BIT     (0x04ULL << 48)
#define CAIHONG_ABL_UNBOOTABLE_BIT (0x80ULL << 48)

typedef struct {
  UINT64                          Revision;
  EFI_STATUS (EFIAPI *ProcessPilImageExt) (CONST CHAR16 *ImageName);
} CAIHONG_PIL_PROTOCOL;

typedef struct {
  EFI_HANDLE    Handle;
  VOID          *Interface;
} HIDDEN_BASIC_DATA;

STATIC EFI_GUID  mFePartitionGuid = {
  0xFE2555BE, 0xD716, 0x4686, { 0xB9, 0xD0, 0x79, 0xDB, 0x59, 0x21, 0xB7, 0x0D }
};
STATIC EFI_GUID  mBasicDataGuid = {
  0xEBD0A0A2, 0xB9E5, 0x4433, { 0x87, 0xC0, 0x68, 0xB6, 0xB7, 0x26, 0x99, 0xC7 }
};
STATIC EFI_GUID  mPilGuid = {
  0x1F4F1DA3, 0x4D8D, 0x4894, { 0xBA, 0x2A, 0x13, 0xD3, 0x20, 0x7F, 0x97, 0x39 }
};

STATIC BOOLEAN    mDone;

STATIC EFI_GUID  mPilProxyFileGuid = {
  0x8CF9C920, 0xD5E6, 0x4DAC, { 0xBE, 0xF9, 0x6E, 0x6A, 0x4E, 0xEC, 0x7A, 0xDD }
};
STATIC EFI_GUID  mPilFileGuid = {
  0x1D317734, 0x4083, 0x47C6, { 0x83, 0xEA, 0xE3, 0xA4, 0x2F, 0x2A, 0x6B, 0xFF }
};

/**
  Load one stock PIL executable from the FV and start it.

  The two vendor PEs are packed as FREEFORM files (no dispatch) because a
  binary-only INF cannot carry its DEPEX through GenFds. Starting them from
  the BDS application level keeps them out of the DXE dispatch order while
  still giving PILDxe the application context the stock charger flow uses.
**/
STATIC EFI_STATUS
StartVendorPilImage (
  IN EFI_GUID  *FileGuid,
  IN CONST CHAR8  *Name
  )
{
  EFI_STATUS                     Status;
  EFI_HANDLE                     *Handles;
  UINTN                          Count;
  UINTN                          Index;
  EFI_FIRMWARE_VOLUME2_PROTOCOL  *Fv;
  VOID                           *Buffer;
  UINTN                          Size;
  UINT32                         AuthStatus;
  EFI_HANDLE                     ImageHandle;

  Handles = NULL;
  Count   = 0;
  Status  = gBS->LocateHandleBuffer (ByProtocol, &gEfiFirmwareVolume2ProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: no FV2 handles %r\n", Status));
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (Index = 0; Index < Count; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiFirmwareVolume2ProtocolGuid, (VOID **)&Fv))) {
      continue;
    }

    Buffer     = NULL;
    Size       = 0;
    AuthStatus = 0;
    Status     = Fv->ReadSection (Fv, FileGuid, EFI_SECTION_PE32, 0, &Buffer, &Size, &AuthStatus);
    if (EFI_ERROR (Status) || (Buffer == NULL) || (Size == 0)) {
      continue;
    }

    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %a FV image size=%lu\n", Name, (UINT64)Size));
    Status = gBS->LoadImage (FALSE, gImageHandle, NULL, Buffer, Size, &ImageHandle);
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %a LoadImage=%r\n", Name, Status));
    if (!EFI_ERROR (Status)) {
      Status = gBS->StartImage (ImageHandle, NULL, NULL);
      DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %a StartImage=%r\n", Name, Status));
    }
    break;
  }

  FreePool (Handles);
  return Status;
}

STATIC VOID
AdspPilMarker (
  IN CONST CHAR8  *Text
  )
{
  EFI_HANDLE                       *Handles;
  UINTN                            Count;
  UINTN                            Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *Probe;
  EFI_FILE_PROTOCOL                *File;
  UINTN                            Length;
  EFI_STATUS                       Status;

  Handles = NULL;
  Count   = 0;
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles))) {
    return;
  }

  for (Index = 0; Index < Count; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&FileSystem)) ||
        EFI_ERROR (FileSystem->OpenVolume (FileSystem, &Root))) {
      continue;
    }

    Status = Root->Open (
                    Root,
                    &Probe,
                    L"\\EFI\\BOOT\\BOOTAA64.EFI",
                    EFI_FILE_MODE_READ,
                    0
                    );
    if (EFI_ERROR (Status)) {
      Root->Close (Root);
      continue;
    }
    Probe->Close (Probe);

    Status = Root->Open (
                    Root,
                    &File,
                    L"\\caihong-adsp-pil.txt",
                    EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE,
                    0
                    );
    if (!EFI_ERROR (Status)) {
      File->SetPosition (File, 0);
      Length = AsciiStrLen (Text);
      File->Write (File, &Length, (VOID *)Text);
      File->Flush (File);
      File->Close (File);
    }
    Root->Close (Root);
    break;
  }

  gBS->FreePool (Handles);
}

STATIC BOOLEAN
ModemFileIsElf (
  IN EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem,
  IN CONST CHAR16                     *Path
  )
{
  EFI_FILE_PROTOCOL  *Root;
  EFI_FILE_PROTOCOL  *File;
  UINT32             Magic;
  UINTN              Size;
  EFI_STATUS         Status;

  Status = FileSystem->OpenVolume (FileSystem, &Root);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  Status = Root->Open (Root, &File, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    Root->Close (Root);
    return FALSE;
  }

  Size   = sizeof (Magic);
  Status = File->Read (File, &Size, &Magic);
  File->Close (File);
  Root->Close (Root);
  return !EFI_ERROR (Status) && (Size == sizeof (Magic)) && (Magic == 0x464C457F);
}

STATIC EFI_HANDLE
FindActiveModemHandle (
  OUT CONST CHAR16  **SlotName
  )
{
  EFI_HANDLE  *Handles;
  UINTN       Count;
  UINTN       Index;
  UINTN       Found;
  EFI_HANDLE  Result;

  *SlotName = NULL;
  Result    = NULL;
  Found     = 0;
  Handles   = NULL;
  Count     = 0;

  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiPartitionInfoProtocolGuid, NULL, &Count, &Handles))) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: no partition info handles\n"));
    return NULL;
  }

  for (Index = 0; Index < Count; Index++) {
    EFI_PARTITION_INFO_PROTOCOL  *Info;
    UINT64                       Attributes;
    BOOLEAN                      IsA;
    BOOLEAN                      IsB;
    BOOLEAN                      Active;

    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiPartitionInfoProtocolGuid, (VOID **)&Info)) ||
        (Info == NULL) || (Info->Type != PARTITION_TYPE_GPT)) {
      continue;
    }

    IsA = (StrCmp (Info->Info.Gpt.PartitionName, L"modem_a") == 0);
    IsB = (StrCmp (Info->Info.Gpt.PartitionName, L"modem_b") == 0);
    if (!IsA && !IsB) {
      continue;
    }

    Attributes = Info->Info.Gpt.Attributes;
    Active     = ((Attributes & CAIHONG_ABL_ACTIVE_BIT) != 0) &&
                 ((Attributes & CAIHONG_ABL_PRIORITY_MASK) != 0) &&
                 ((Attributes & CAIHONG_ABL_UNBOOTABLE_BIT) == 0);
    if (!Active) {
      continue;
    }

    Result    = Handles[Index];
    *SlotName = Info->Info.Gpt.PartitionName;
    Found++;
  }

  if (Found != 1) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: active modem matches=%lu (need 1)\n", (UINT64)Found));
    Result = NULL;
  } else {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: selected %s handle=%p\n", *SlotName, Result));
  }

  gBS->FreePool (Handles);
  return Result;
}

STATIC BOOLEAN
HasAdspFirmware (
  IN EFI_HANDLE      Handle,
  IN CONST CHAR16   *SlotName
  )
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem;
  BOOLEAN                          DtbOk;
  BOOLEAN                          AdspOk;

  if (EFI_ERROR (gBS->HandleProtocol (Handle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&FileSystem)) ||
      (FileSystem == NULL)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %s has no SimpleFileSystem\n", SlotName));
    return FALSE;
  }

  DtbOk  = ModemFileIsElf (FileSystem, L"\\image\\adsp_dtb.mdt");
  AdspOk = ModemFileIsElf (FileSystem, L"\\image\\adsp.mdt");
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %s ELF image adsp_dtb=%u adsp=%u\n", SlotName, DtbOk, AdspOk));
  return DtbOk && AdspOk;
}

STATIC VOID
RestoreBasicData (
  IN HIDDEN_BASIC_DATA  *Hidden,
  IN UINTN              HiddenCount
  )
{
  UINTN       Index;
  EFI_STATUS  Status;

  for (Index = 0; Index < HiddenCount; Index++) {
    Status = gBS->InstallProtocolInterface (
                    &Hidden[Index].Handle,
                    &mBasicDataGuid,
                    EFI_NATIVE_INTERFACE,
                    Hidden[Index].Interface
                    );
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: restore basic-data handle=%p %r\n", Hidden[Index].Handle, Status));
  }

  if (Hidden != NULL) {
    FreePool (Hidden);
  }
}

STATIC VOID
StartAdsp (
  IN EFI_HANDLE      ModemHandle,
  IN CONST CHAR16   *SlotName
  )
{
  EFI_PARTITION_INFO_PROTOCOL  *PartitionInfo;
  EFI_PARTITION_ENTRY          *Entry;
  CAIHONG_PIL_PROTOCOL         *Pil;
  EFI_HANDLE                   *BasicHandles;
  UINTN                        BasicCount;
  UINTN                        Index;
  UINTN                        HiddenCount;
  HIDDEN_BASIC_DATA            *Hidden;
  VOID                         *BasicInterface;
  BOOLEAN                      FeInstalled;
  EFI_STATUS                   Status;

  BasicHandles = NULL;
  BasicCount   = 0;
  Hidden       = NULL;
  HiddenCount  = 0;
  FeInstalled  = FALSE;

  Status = gBS->LocateProtocol (&mPilGuid, NULL, (VOID **)&Pil);
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: LocateProtocol(PIL)=%r interface=%p\n", Status, Pil));
  if (EFI_ERROR (Status) || (Pil == NULL) || (Pil->ProcessPilImageExt == NULL)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: PIL protocol unavailable; ADSP not started %s\n", SlotName));
    return;
  }

  Status = gBS->HandleProtocol (ModemHandle, &gEfiPartitionInfoProtocolGuid, (VOID **)&PartitionInfo);
  if (EFI_ERROR (Status) || (PartitionInfo == NULL) || (PartitionInfo->Type != PARTITION_TYPE_GPT)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: modem partition info unavailable %r\n", Status));
    return;
  }

  Status = gBS->HandleProtocol (ModemHandle, &mBasicDataGuid, &BasicInterface);
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %s basic-data interface=%p %r\n", SlotName, BasicInterface, Status));
  if (EFI_ERROR (Status)) {
    return;
  }

  Entry = AllocateCopyPool (sizeof (*Entry), &PartitionInfo->Info.Gpt);
  if (Entry == NULL) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: no memory for partition entry\n"));
    return;
  }

  DEBUG ((
    DEBUG_ERROR,
    "CaiHongAdspPil: publish FE2555BE name=%s start=%lx end=%lx\n",
    Entry->PartitionName,
    (UINT64)Entry->StartingLBA,
    (UINT64)Entry->EndingLBA
    ));
  Status = gBS->InstallProtocolInterface (
                  &ModemHandle,
                  &mFePartitionGuid,
                  EFI_NATIVE_INTERFACE,
                  Entry
                  );
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: install FE2555BE %r\n", Status));
  if (EFI_ERROR (Status)) {
    FreePool (Entry);
    return;
  }

  FeInstalled = TRUE;

  Status = gBS->LocateHandleBuffer (ByProtocol, &mBasicDataGuid, NULL, &BasicCount, &BasicHandles);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: basic-data handles unavailable %r\n", Status));
    goto Cleanup;
  }
  if (BasicCount == 0) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: no basic-data handles; refusing PIL call\n"));
    goto Cleanup;
  }

  if (BasicCount != 0) {
    Hidden = AllocateZeroPool (BasicCount * sizeof (*Hidden));
    if (Hidden == NULL) {
      DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: no memory for protocol restore list\n"));
      goto Cleanup;
    } else {
      for (Index = 0; Index < BasicCount; Index++) {
        if (BasicHandles[Index] == ModemHandle) {
          continue;
        }

        BasicInterface = NULL;
        Status = gBS->HandleProtocol (BasicHandles[Index], &mBasicDataGuid, &BasicInterface);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: read basic-data handle=%p %r\n", BasicHandles[Index], Status));
          goto Cleanup;
        }

        Status = gBS->UninstallProtocolInterface (BasicHandles[Index], &mBasicDataGuid, BasicInterface);
        if (!EFI_ERROR (Status)) {
          Hidden[HiddenCount].Handle    = BasicHandles[Index];
          Hidden[HiddenCount].Interface = BasicInterface;
          HiddenCount++;
        } else {
          DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: hide basic-data handle=%p %r\n", BasicHandles[Index], Status));
          goto Cleanup;
        }
      }
    }
  }

  DEBUG ((
    DEBUG_ERROR,
    "CaiHongAdspPil: basic-data total=%lu hidden=%lu kept-modem=%p\n",
    (UINT64)BasicCount,
    (UINT64)HiddenCount,
    ModemHandle
    ));

  AdspPilMarker ("CaiHongAdspPil: before ProcessPilImageExt(FULL_ADSP)\r\n");
  Status = Pil->ProcessPilImageExt (L"FULL_ADSP");
  AdspPilMarker ("CaiHongAdspPil: after ProcessPilImageExt(FULL_ADSP) returned\r\n");
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: ProcessPilImageExt(FULL_ADSP)=%r\n", Status));

Cleanup:
  RestoreBasicData (Hidden, HiddenCount);
  if (BasicHandles != NULL) {
    FreePool (BasicHandles);
  }

  if (FeInstalled) {
    Status = gBS->UninstallProtocolInterface (ModemHandle, &mFePartitionGuid, Entry);
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: remove FE2555BE %r\n", Status));
    FreePool (Entry);
  }
}

//
// Own PIL loader (route 1): read the split ELF from the active modem slot,
// build the hash metadata the same way the stock PIL path does and drive the
// three TZ SIP calls directly. This replaces the vendor PILDxe contract whose
// segment stage could not be observed.
//
#define CAIHONG_MDT_TYPE_MASK      (7U << 24)
#define CAIHONG_MDT_TYPE_HASH      (2U << 24)
#define CAIHONG_MDT_RELOCATABLE    BIT27

#define CAIHONG_SCM_PIL_INIT       0x42000201U
#define CAIHONG_SCM_PIL_MEM_SETUP  0x42000202U
#define CAIHONG_SCM_PIL_AUTH_RESET 0x42000205U

typedef struct {
  UINT8   e_ident[16];
  UINT16  e_type;
  UINT16  e_machine;
  UINT32  e_version;
  UINT32  e_entry;
  UINT32  e_phoff;
  UINT32  e_shoff;
  UINT32  e_flags;
  UINT16  e_ehsize;
  UINT16  e_phentsize;
  UINT16  e_phnum;
  UINT16  e_shentsize;
  UINT16  e_shnum;
  UINT16  e_shstrndx;
} CAIHONG_ELF32_EHDR;

typedef struct {
  UINT32  p_type;
  UINT32  p_offset;
  UINT32  p_vaddr;
  UINT32  p_paddr;
  UINT32  p_filesz;
  UINT32  p_memsz;
  UINT32  p_flags;
  UINT32  p_align;
} CAIHONG_ELF32_PHDR;

STATIC
VOID
PilMark (
  IN UINT32       PasId,
  IN CONST CHAR8  *Text
  )
{
  CHAR8  Buf[96];

  AsciiSPrint (Buf, sizeof (Buf), "CaiHongPil: pas=%u %a\r\n", PasId, Text);
  AdspPilMarker (Buf);
}

STATIC
EFI_STATUS
CaiHongPilReadFile (
  IN EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs,
  IN CONST CHAR16                     *Path,
  OUT VOID                            **Buffer,
  OUT UINTN                           *Length
  )
{
  EFI_FILE_PROTOCOL  *Root;
  EFI_FILE_PROTOCOL  *File;
  EFI_STATUS         Status;
  UINTN              Capacity;
  UINTN              Total;
  UINT8              *Data;
  UINT8              *New;

  *Buffer = NULL;
  *Length = 0;
  Status  = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Root->Open (Root, &File, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    Root->Close (Root);
    return Status;
  }

  Capacity = 64 * 1024;
  Total    = 0;
  Data     = AllocatePool (Capacity);
  if (Data == NULL) {
    File->Close (File);
    Root->Close (Root);
    return EFI_OUT_OF_RESOURCES;
  }

  for (;;) {
    UINTN  Want;

    if (Total == Capacity) {
      New = AllocatePool (Capacity * 2);
      if (New == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }

      CopyMem (New, Data, Total);
      FreePool (Data);
      Data     = New;
      Capacity = Capacity * 2;
    }

    Want   = Capacity - Total;
    Status = File->Read (File, &Want, Data + Total);
    if (EFI_ERROR (Status)) {
      break;
    }

    Total += Want;
    if (Want == 0) {
      break;
    }
  }

  File->Close (File);
  Root->Close (Root);

  if (EFI_ERROR (Status)) {
    FreePool (Data);
    return Status;
  }

  *Buffer = Data;
  *Length = Total;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
CaiHongPilLoadOne (
  IN EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs,
  IN CONST CHAR16                     *BasePath,
  IN UINT32                           PasId
  )
{
  EFI_STATUS          Status;
  CHAR16              Path[128];
  VOID                *Mdt;
  UINTN               MdtSize;
  CAIHONG_ELF32_EHDR  Ehdr;
  CAIHONG_ELF32_PHDR  Phdr;
  CAIHONG_ELF32_PHDR  HashPhdr;
  UINTN               Index;
  UINTN               HashIndex;
  UINTN               MetaPages;
  UINT64              EhdrSize;
  UINT64              HashSize;
  VOID                *Metadata;
  UINT64              MinAddr;
  UINT64              MaxAddr;
  BOOLEAN             Relocate;
  QCOM_SCM_PROTOCOL   *Scm;
  UINT64              Params[4];
  UINT64              Results[4];

  Mdt = NULL;
  StrCpyS (Path, ARRAY_SIZE (Path), BasePath);
  StrCatS (Path, ARRAY_SIZE (Path), L".mdt");
  Status = CaiHongPilReadFile (Fs, Path, &Mdt, &MdtSize);
  DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u read %s size=%lu %r\n", PasId, Path, (UINT64)MdtSize, Status));
  if (EFI_ERROR (Status) || (MdtSize < sizeof (CAIHONG_ELF32_EHDR))) {
    PilMark (PasId, "mdt read failed");
    return EFI_LOAD_ERROR;
  }
  PilMark (PasId, "mdt read ok");

  CopyMem (&Ehdr, Mdt, sizeof (Ehdr));
  if ((Ehdr.e_ident[0] != 0x7F) || (Ehdr.e_ident[1] != 'E') ||
      (Ehdr.e_ident[2] != 'L') || (Ehdr.e_ident[3] != 'F') ||
      (Ehdr.e_phentsize != sizeof (CAIHONG_ELF32_PHDR))) {
    DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u bad ELF header\n", PasId));
    FreePool (Mdt);
    return EFI_LOAD_ERROR;
  }

  HashIndex = 0;
  ZeroMem (&HashPhdr, sizeof (HashPhdr));
  for (Index = 1; Index < Ehdr.e_phnum; Index++) {
    CopyMem (&Phdr, (UINT8 *)Mdt + Ehdr.e_phoff + Index * sizeof (Phdr), sizeof (Phdr));
    if ((Phdr.p_flags & CAIHONG_MDT_TYPE_MASK) == CAIHONG_MDT_TYPE_HASH) {
      HashIndex = Index;
      CopyMem (&HashPhdr, &Phdr, sizeof (HashPhdr));
      break;
    }
  }

  if (HashIndex == 0) {
    DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u no hash segment\n", PasId));
    FreePool (Mdt);
    return EFI_LOAD_ERROR;
  }

  CopyMem (&Phdr, (UINT8 *)Mdt + Ehdr.e_phoff, sizeof (Phdr));
  EhdrSize = Phdr.p_filesz;
  HashSize = HashPhdr.p_filesz;
  DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u ehdr=%lu hash=%lu (segment %lu)\n", PasId, EhdrSize, HashSize, (UINT64)HashIndex));

  MetaPages = EFI_SIZE_TO_PAGES ((UINTN)(EhdrSize + HashSize));
  {
    EFI_PHYSICAL_ADDRESS  MetaAddr;

    MetaAddr = 0xFFFFFFFFULL;
    Status   = gBS->AllocatePages (AllocateMaxAddress, EfiBootServicesData, MetaPages, &MetaAddr);
    if (EFI_ERROR (Status)) {
      FreePool (Mdt);
      return EFI_OUT_OF_RESOURCES;
    }

    Metadata = (VOID *)(UINTN)MetaAddr;
  }

  ZeroMem (Metadata, MetaPages * EFI_PAGE_SIZE);

  CopyMem (Metadata, Mdt, (UINTN)EhdrSize);
  if ((EhdrSize + HashSize) == MdtSize) {
    CopyMem ((UINT8 *)Metadata + EhdrSize, (UINT8 *)Mdt + EhdrSize, (UINTN)HashSize);
  } else if ((UINT64)HashPhdr.p_offset + HashSize <= MdtSize) {
    CopyMem ((UINT8 *)Metadata + EhdrSize, (UINT8 *)Mdt + HashPhdr.p_offset, (UINTN)HashSize);
  } else {
    VOID   *SegBuf;
    UINTN  SegSize;
    CHAR16 Name[4];

    StrCpyS (Path, ARRAY_SIZE (Path), BasePath);
    Name[0] = L'b';
    Name[1] = (CHAR16)(L'0' + HashIndex / 10);
    Name[2] = (CHAR16)(L'0' + HashIndex % 10);
    Name[3] = 0;
    StrCatS (Path, ARRAY_SIZE (Path), Name);
    SegBuf = NULL;
    Status = CaiHongPilReadFile (Fs, Path, &SegBuf, &SegSize);
    if (EFI_ERROR (Status) || (SegSize < HashSize)) {
      DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u hash segment read %s %r\n", PasId, Path, Status));
      FreePages (Metadata, MetaPages);
      FreePool (Mdt);
      return EFI_LOAD_ERROR;
    }

    CopyMem ((UINT8 *)Metadata + EhdrSize, SegBuf, (UINTN)HashSize);
    FreePool (SegBuf);
  }

  PilMark (PasId, "metadata ok");
  WriteBackDataCacheRange (Metadata, (UINTN)(EhdrSize + HashSize));
  Status = gBS->LocateProtocol (&gQcomScmProtocolGuid, NULL, (VOID **)&Scm);
  if (EFI_ERROR (Status) || (Scm == NULL)) {
    DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u no SCM protocol %r\n", PasId, Status));
    FreePages (Metadata, MetaPages);
    FreePool (Mdt);
    return EFI_DEVICE_ERROR;
  }

  PilMark (PasId, "scm located");
  ZeroMem (Params, sizeof (Params));
  Params[0] = PasId;
  Params[1] = (UINT64)(UINTN)Metadata;
  PilMark (PasId, "call init");
  Status    = Scm->ScmSipSysCall (Scm, CAIHONG_SCM_PIL_INIT, 0x82, Params, Results);
  if (!EFI_ERROR (Status) && (Results[1] != 0)) {
    Status = EFI_DEVICE_ERROR;
  }
  DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u init=%r ret0=%lx\n", PasId, Status, Results[0]));
  PilMark (PasId, "init done");
  if (EFI_ERROR (Status)) {
    FreePages (Metadata, MetaPages);
    FreePool (Mdt);
    return Status;
  }

  MinAddr  = ~(UINT64)0;
  MaxAddr  = 0;
  Relocate = FALSE;
  for (Index = 1; Index < Ehdr.e_phnum; Index++) {
    CopyMem (&Phdr, (UINT8 *)Mdt + Ehdr.e_phoff + Index * sizeof (Phdr), sizeof (Phdr));
    if ((Phdr.p_type != 1) || ((Phdr.p_flags & CAIHONG_MDT_TYPE_MASK) == CAIHONG_MDT_TYPE_HASH) || (Phdr.p_memsz == 0)) {
      continue;
    }

    if ((Phdr.p_flags & CAIHONG_MDT_RELOCATABLE) != 0) {
      Relocate = TRUE;
    }

    if (Phdr.p_paddr < MinAddr) {
      MinAddr = Phdr.p_paddr;
    }

    if ((UINT64)Phdr.p_paddr + Phdr.p_memsz > MaxAddr) {
      MaxAddr = ALIGN_VALUE ((UINT64)Phdr.p_paddr + Phdr.p_memsz, 0x1000);
    }
  }

  if (Relocate) {
    ZeroMem (Params, sizeof (Params));
    Params[0] = PasId;
    Params[1] = MinAddr;
    Params[2] = MaxAddr - MinAddr;
    Status    = Scm->ScmSipSysCall (Scm, CAIHONG_SCM_PIL_MEM_SETUP, 0x3, Params, Results);
  if (!EFI_ERROR (Status) && (Results[1] != 0)) {
    Status = EFI_DEVICE_ERROR;
  }
    DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u mem=%r range=%lx+%lx\n", PasId, Status, MinAddr, MaxAddr - MinAddr));
    PilMark (PasId, "mem_setup done");
    if (EFI_ERROR (Status)) {
      FreePages (Metadata, MetaPages);
      FreePool (Mdt);
      return Status;
    }
  }

  for (Index = 1; Index < Ehdr.e_phnum; Index++) {
    UINT8  *Dest;

    CopyMem (&Phdr, (UINT8 *)Mdt + Ehdr.e_phoff + Index * sizeof (Phdr), sizeof (Phdr));
    if ((Phdr.p_type != 1) || ((Phdr.p_flags & CAIHONG_MDT_TYPE_MASK) == CAIHONG_MDT_TYPE_HASH) || (Phdr.p_memsz == 0)) {
      continue;
    }

    Dest = (UINT8 *)(UINTN)Phdr.p_paddr;
    if (Phdr.p_filesz != 0) {
      VOID    *SegBuf;
      UINTN   SegSize;
      CHAR16  Name[4];

      StrCpyS (Path, ARRAY_SIZE (Path), BasePath);
      Name[0] = L'b';
      Name[1] = (CHAR16)(L'0' + Index / 10);
      Name[2] = (CHAR16)(L'0' + Index % 10);
      Name[3] = 0;
      StrCatS (Path, ARRAY_SIZE (Path), Name);
      SegBuf = NULL;
      Status = CaiHongPilReadFile (Fs, Path, &SegBuf, &SegSize);
      if (EFI_ERROR (Status) || (SegSize != Phdr.p_filesz)) {
        DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u segment %lu %s size=%lu want=%u %r\n",
                PasId, (UINT64)Index, Path, (UINT64)SegSize, Phdr.p_filesz, Status));
        FreePages (Metadata, MetaPages);
        FreePool (Mdt);
        return EFI_LOAD_ERROR;
      }

      CopyMem (Dest, SegBuf, Phdr.p_filesz);
      FreePool (SegBuf);
      WriteBackDataCacheRange (Dest, Phdr.p_memsz);
    }

    if (Phdr.p_memsz > Phdr.p_filesz) {
      ZeroMem (Dest + Phdr.p_filesz, Phdr.p_memsz - Phdr.p_filesz);
    }
  }

  PilMark (PasId, "segments loaded");
  MemoryFence ();
  ZeroMem (Params, sizeof (Params));
  Params[0] = PasId;
  Status    = Scm->ScmSipSysCall (Scm, CAIHONG_SCM_PIL_AUTH_RESET, 0x1, Params, Results);
  if (!EFI_ERROR (Status) && (Results[1] != 0)) {
    Status = EFI_DEVICE_ERROR;
  }
  DEBUG ((DEBUG_ERROR, "CaiHongPil: pas=%u auth_reset=%r\n", PasId, Status));
  PilMark (PasId, "auth_reset done");

  FreePages (Metadata, MetaPages);
  FreePool (Mdt);
  return Status;
}

STATIC
EFI_STATUS
CaiHongPilLoadAll (
  IN EFI_HANDLE  ModemHandle
  )
{
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_STATUS                       Status;

  Status = gBS->HandleProtocol (ModemHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CaiHongPilLoadOne (Fs, L"\\image\\adsp_dtb", 36);
  DEBUG ((DEBUG_ERROR, "CaiHongPil: adsp_dtb done %r\n", Status));
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CaiHongPilLoadOne (Fs, L"\\image\\adsp", 1);
  DEBUG ((DEBUG_ERROR, "CaiHongPil: adsp done %r\n", Status));
  return Status;
}

EFI_STATUS
EFIAPI
CaiHongAdspPilStart (
  VOID
  )
{
  EFI_HANDLE      ModemHandle;
  CONST CHAR16    *SlotName;
  EFI_STATUS      Status;

  if (mDone) {
    return EFI_SUCCESS;
  }

  AdspPilMarker ("CaiHongAdspPil: app-level start begin\r\n");
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: BDS application-level start begin\n"));
  ModemHandle = FindActiveModemHandle (&SlotName);
  if (ModemHandle == NULL) {
    return EFI_NOT_FOUND;
  }

  if (!HasAdspFirmware (ModemHandle, SlotName)) {
    DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: %s ADSP ELF files missing; refusing to start\n", SlotName));
    return EFI_NOT_FOUND;
  }

  mDone = TRUE;
  Status = CaiHongPilLoadAll (ModemHandle);
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: own PIL loader=%r\n", Status));
  if (EFI_ERROR (Status)) {
    StartVendorPilImage (&mPilProxyFileGuid, "PILProxyDxe");
    StartVendorPilImage (&mPilFileGuid, "PILDxe");
    {
      EFI_GUID    ProxyGuid = { 0x36FE27E1, 0x33E9, 0x45AD, { 0x98, 0xDA, 0xC8, 0x84, 0x38, 0xCA, 0x88, 0x16 } };
      EFI_GUID    ChipGuid  = { 0xB0760469, 0x970C, 0x487A, { 0xA4, 0xB5, 0x28, 0xDB, 0x7B, 0x45, 0xCE, 0xF1 } };
      VOID        *Ifc;
      EFI_STATUS  St;

      Ifc = NULL;
      St  = gBS->LocateProtocol (&ProxyGuid, NULL, &Ifc);
      DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: locate PIL proxy protocol=%r ifc=%p\n", St, Ifc));
      Ifc = NULL;
      St  = gBS->LocateProtocol (&ChipGuid, NULL, &Ifc);
      DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: locate chipinfo protocol=%r ifc=%p\n", St, Ifc));
    }
    StartAdsp (ModemHandle, SlotName);
  }
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: BDS application-level start end\n"));
  return EFI_SUCCESS;
}

STATIC CAIHONG_ADSP_PIL_PROTOCOL  mAdspPilProtocol = {
  CAIHONG_ADSP_PIL_PROTOCOL_REVISION,
  CaiHongAdspPilStart
};

/**
  ReadyToBoot retry: BDS AfterConsole runs before block devices are
  connected, so the modem partition handle only exists later.
**/
STATIC VOID
EFIAPI
CaiHongAdspPilReadyToBoot (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_STATUS  Status;

  Status = CaiHongAdspPilStart ();
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: ReadyToBoot start=%r\n", Status));
}

EFI_STATUS
EFIAPI
CaiHongAdspPilInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  EFI_EVENT   ReadyToBootEvent;

  Status = gBS->InstallProtocolInterface (
                  &ImageHandle,
                  &gCaiHongAdspPilProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mAdspPilProtocol
                  );
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: install app-level entry %r\n", Status));

  ReadyToBootEvent = NULL;
  Status           = gBS->CreateEventEx (
                            EVT_NOTIFY_SIGNAL,
                            TPL_CALLBACK,
                            CaiHongAdspPilReadyToBoot,
                            NULL,
                            &gEfiEventReadyToBootGuid,
                            &ReadyToBootEvent
                            );
  DEBUG ((DEBUG_ERROR, "CaiHongAdspPil: ReadyToBoot callback %r\n", Status));
  return EFI_SUCCESS;
}
