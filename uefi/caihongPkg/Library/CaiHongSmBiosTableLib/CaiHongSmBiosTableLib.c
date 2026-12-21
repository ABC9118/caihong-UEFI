/** @file
  caihong board SMBIOS table values (iter3.51, P0).

  Replaces QcomPkg/Library/SmBiosTableLib.  In the open-source build the vendor
  in-box drivers that publish the EFI Clock / DDR Info / Chip Info protocols do
  not exist, so the Qcom lib logs "Failed to Locate ... Protocol" and leaves
  SMBIOS Type1 System Family, Type4 CPU speeds and Type17 DDR fields at their
  "Not Specified" / 0 defaults.  We fill them from caihong live truth:

    Type1  System Family        = "SM8650-AB"   (SOC_TYPE=2; also PcdSmbiosProcessorPartNumber)
    Type4  Max/Current Speed    = 3302 MHz      (cpu7 X4: 3302400 kHz, cpu2-4 A720: 3148.8)
    Type17 MemoryType           = LPDDR5
           Speed / Configured   = 8448 MT/s     (ddr-freq-table top 4225024 kHz -> 4225 MHz DDR
                                                 clock, x2 = 8450 MT/s; SMBIOS Speed counts MT/s —
                                                 note the classic vendor bug of writing the MHz
                                                 clock here is half the real MT/s value)

  No heap allocation -> PlatformSmBiosCleanUp is a no-op.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Base.h>
#include <Library/SmBiosTableLib.h>

VOID
PlatformUpdateSmBiosTables (
  IN OUT EFI_SMBIOS_TABLES *SmBiosTables
  )
{
  if (SmBiosTables == NULL) {
    return;
  }

  //
  // Type1: Strings[5] is the System Family string (Table.Family = 6)
  //
  if (SmBiosTables->Type1 != NULL) {
    SmBiosTables->Type1->Strings[5] = "SM8650-AB";
  }

  //
  // Type4: CPU speed(s) in MHz + vendor strings (indices 0=Sockets, 1=Manufacturer)
  //
  if (SmBiosTables->Type4 != NULL) {
    SmBiosTables->Type4->Strings[0]          = "Qualcomm";
    SmBiosTables->Type4->Strings[1]          = "Qualcomm";
    SmBiosTables->Type4->Table.MaxSpeed      = 3302;
    SmBiosTables->Type4->Table.CurrentSpeed  = 3302;
  }

  //
  // Type17: memory device type + speeds in MT/s
  //
  if (SmBiosTables->Type17 != NULL) {
    SmBiosTables->Type17->Table.MemoryType                   = MemoryTypeLpddr5;
    SmBiosTables->Type17->Table.Speed                        = 8448;
    SmBiosTables->Type17->Table.ConfiguredMemoryClockSpeed   = 8448;
  }
}

VOID
PlatformSmBiosCleanUp (
  IN OUT EFI_SMBIOS_TABLES *SmBiosTables
  )
{
  (VOID)SmBiosTables;
}
