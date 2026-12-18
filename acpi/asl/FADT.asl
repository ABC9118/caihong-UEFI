/*
 * caihong minimal FADT compile smoke skeleton.
 *
 * Planned validation:
 * - HW_REDUCED_ACPI
 * - ARM_BOOT_ARCH and PSCI/SMCCC evidence
 * - no legacy PM blocks unless proven to exist
 *
 * The empty table below is not a final FADT.
 */
DefinitionBlock ("FADT.aml", "FACP", 6, "CAIHONG", "CAIHONG", 0x20261218)
{
}
