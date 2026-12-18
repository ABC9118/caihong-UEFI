/*
 * caihong minimal GTDT compile smoke skeleton.
 *
 * Candidate evidence:
 * - ARMv8 architected timer, clock-frequency 19200000
 * - Live arch_timer interrupt visible as GICv3 27
 * - DT timer PPI cells require careful conversion before ACPI GTDT generation
 *
 * NEL2, Always-On flags and timer interrupts are not final.
 */
DefinitionBlock ("GTDT.aml", "GTDT", 1, "CAIHONG", "CAIHONG", 0x20261218)
{
}
