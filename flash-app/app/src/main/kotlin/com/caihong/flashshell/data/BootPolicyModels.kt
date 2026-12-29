package com.caihong.flashshell.data

/**
 * Contract reserved for the later SunUEFI boot-policy integration. The app
 * currently has no writer for this model; firmware and file-page wiring land in
 * a separate batch so the app UI can be tested without touching boot settings.
 */
data class SunUefiBootEntry(
    val id: String,
    val label: String,
    val efiPath: String,
    val enabled: Boolean = true,
)

data class SunUefiBootPolicy(
    val version: Int = 1,
    val timeoutSeconds: Int = 3,
    val bootNextId: String? = null,
    val entries: List<SunUefiBootEntry> = emptyList(),
)

object SunUefiBootPolicyContract {
    const val EspConfigPath = "/EFI/CaiHong/boot-policy.dat"
    const val FormatVersion = 1
}
