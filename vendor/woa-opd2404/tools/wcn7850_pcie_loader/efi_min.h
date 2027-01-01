// SPDX-License-Identifier: BSD-2-Clause-Patent - Auto-generated from EDK2 headers (UefiSpec.h / LoadedImage.h / SimpleFileSystem.h / PiDxeCis.h). Do not edit manually.
#pragma once
typedef unsigned char UINT8; typedef unsigned short UINT16; typedef unsigned int UINT32; typedef unsigned long long UINT64;
typedef long long INT64; typedef int INT32; typedef unsigned long long UINTN; typedef long long INTN;
typedef unsigned char BOOLEAN; typedef char CHAR8; typedef unsigned short CHAR16; typedef void VOID;
typedef UINT64 EFI_STATUS; typedef void *EFI_HANDLE; typedef UINT64 EFI_PHYSICAL_ADDRESS;
#define IN
#define OUT
#define OPTIONAL
#define EFIAPI
#define TRUE 1
#define FALSE 0
#define NULL ((void*)0)
#define EFI_SUCCESS 0ULL
#define EFI_ERROR(s) (((UINT64)(s) >> 63) != 0)
#define EFI_MEMORY_UC 0x0000000000000001ULL
#define EFI_MEMORY_XP 0x0000000000004000ULL
typedef struct { UINT32 Data1; UINT16 Data2; UINT16 Data3; UINT8 Data4[8]; } EFI_GUID;
typedef struct { UINT64 Signature; UINT32 Revision; UINT32 HeaderSize; UINT32 CRC32; UINT32 Reserved; } EFI_TABLE_HEADER;
typedef struct { UINT64 Size; EFI_GUID VendorGuid; } EFI_CONFIGURATION_TABLE;
typedef struct _EFI_BOOT_SERVICES {
  EFI_TABLE_HEADER Hdr;
  VOID *RaiseTPL;
  VOID *RestoreTPL;
  VOID *AllocatePages;
  VOID *FreePages;
  VOID *GetMemoryMap;
  VOID *AllocatePool;
  VOID *FreePool;
  VOID *CreateEvent;
  VOID *SetTimer;
  VOID *WaitForEvent;
  VOID *SignalEvent;
  VOID *CloseEvent;
  VOID *CheckEvent;
  VOID *InstallProtocolInterface;
  VOID *ReinstallProtocolInterface;
  VOID *UninstallProtocolInterface;
  VOID *HandleProtocol;
  VOID *Reserved;
  VOID *RegisterProtocolNotify;
  VOID *LocateHandle;
  VOID *LocateDevicePath;
  VOID *InstallConfigurationTable;
  VOID *LoadImage;
  VOID *StartImage;
  VOID *Exit;
  VOID *UnloadImage;
  VOID *ExitBootServices;
  VOID *GetNextMonotonicCount;
  VOID *Stall;
  VOID *SetWatchdogTimer;
  VOID *ConnectController;
  VOID *DisconnectController;
  VOID *OpenProtocol;
  VOID *CloseProtocol;
  VOID *OpenProtocolInformation;
  VOID *ProtocolsPerHandle;
  VOID *LocateHandleBuffer;
  VOID *LocateProtocol;
  VOID *InstallMultipleProtocolInterfaces;
  VOID *UninstallMultipleProtocolInterfaces;
  VOID *CalculateCrc32;
  VOID *CopyMem;
  VOID *SetMem;
  VOID *CreateEventEx;
} EFI_BOOT_SERVICES;
typedef struct _EFI_SYSTEM_TABLE {
  EFI_TABLE_HEADER Hdr;
  VOID *FirmwareVendor;
  UINT32 FirmwareRevision;
  EFI_HANDLE ConsoleInHandle;
  VOID *ConIn;
  EFI_HANDLE ConsoleOutHandle;
  VOID *ConOut;
  EFI_HANDLE StandardErrorHandle;
  VOID *StdErr;
  VOID *RuntimeServices;
  VOID *BootServices;
  UINTN NumberOfTableEntries;
  EFI_CONFIGURATION_TABLE *ConfigurationTable;
} EFI_SYSTEM_TABLE;
typedef struct _EFI_LOADED_IMAGE_PROTOCOL {
  UINT32 Revision;
  EFI_HANDLE ParentHandle;
  VOID *SystemTable;
  EFI_HANDLE DeviceHandle;
  VOID *FilePath;
  VOID *Reserved;
  UINT32 LoadOptionsSize;
  VOID *LoadOptions;
  VOID *ImageBase;
  UINT64 ImageSize;
  UINT32 ImageCodeType;
  UINT32 ImageDataType;
  VOID *Unload;
} EFI_LOADED_IMAGE_PROTOCOL;
typedef struct _EFI_FILE_PROTOCOL {
  UINT64 Revision;
  VOID *Open;
  VOID *Close;
  VOID *Delete;
  VOID *Read;
  VOID *Write;
  VOID *GetPosition;
  VOID *SetPosition;
  VOID *GetInfo;
  VOID *SetInfo;
  VOID *Flush;
  VOID *OpenEx;
  VOID *ReadEx;
  VOID *WriteEx;
  VOID *FlushEx;
} EFI_FILE_PROTOCOL;
typedef struct {
  EFI_STATUS (EFIAPI *InstallAcpiTable)(VOID *This, VOID *AcpiTableBuffer, UINTN AcpiTableBufferSize, UINTN *TableKey);
  EFI_STATUS (EFIAPI *UninstallAcpiTable)(VOID *This, UINTN TableKey);
} EFI_ACPI_TABLE_PROTOCOL;
typedef enum {
  EfiGcdMemoryTypeNonExistent = 0, EfiGcdMemoryTypeReserved = 1, EfiGcdMemoryTypeSystemMemory = 2,
  EfiGcdMemoryTypeMemoryMappedIo = 3, EfiGcdMemoryTypePersistent = 4, EfiGcdMemoryTypeMoreReliable = 5,
  EfiGcdMemoryTypeUnaccepted = 6, EfiGcdMemoryTypeMaximum = 7
} EFI_GCD_MEMORY_TYPE;
typedef struct {
  EFI_PHYSICAL_ADDRESS BaseAddress; UINT64 Length; UINT64 Capabilities; UINT64 Attributes;
  EFI_GCD_MEMORY_TYPE GcdMemoryType; EFI_HANDLE ImageHandle;
} EFI_GCD_MEMORY_SPACE_DESCRIPTOR;
typedef struct _DXE_SERVICES_TABLE {
  EFI_TABLE_HEADER Hdr;
  VOID *AddMemorySpace;
  VOID *AllocateMemorySpace;
  VOID *FreeMemorySpace;
  VOID *RemoveMemorySpace;
  VOID *GetMemorySpaceDescriptor;
  VOID *SetMemorySpaceAttributes;
  VOID *GetMemorySpaceMap;
  VOID *AddIoSpace;
  VOID *AllocateIoSpace;
  VOID *FreeIoSpace;
  VOID *RemoveIoSpace;
  VOID *GetIoSpaceDescriptor;
  VOID *GetIoSpaceMap;
  VOID *Dispatch;
  VOID *Schedule;
  VOID *Trust;
  VOID *ProcessFirmwareVolume;
} DXE_SERVICES_TABLE;
