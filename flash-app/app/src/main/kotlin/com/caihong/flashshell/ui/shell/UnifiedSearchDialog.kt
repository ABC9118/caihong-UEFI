package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.caihong.flashshell.R
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.ui.Screen
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioSearchBar
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

data class UnifiedSearchResult(
    val title: String,
    val subtitle: String,
    val screen: Screen,
    val detailKey: String? = null,
)

@Composable
fun UnifiedSearchDialog(
    onDismiss: () -> Unit,
    onResult: (UnifiedSearchResult) -> Unit,
) {
    val colors = LocalGlassColors.current
    var query by remember { mutableStateOf(TextFieldValue("")) }
    var partitions by remember { mutableStateOf<List<String>>(emptyList()) }
    LaunchedEffect(Unit) {
        partitions = withContext(Dispatchers.IO) {
            runCatching { LivePartitionSource.readByNameAliases() }
                .getOrDefault(emptyList())
        }
    }
    val entries = listOf(
        UnifiedSearchResult(
            stringResource(R.string.nav_home),
            stringResource(R.string.home_title),
            Screen.Home,
        ),
        UnifiedSearchResult(
            stringResource(R.string.nav_partition),
            stringResource(R.string.partition_subtitle),
            Screen.Partition,
        ),
        UnifiedSearchResult(
            stringResource(R.string.nav_files),
            stringResource(R.string.files_subtitle),
            Screen.Files,
        ),
        UnifiedSearchResult(
            stringResource(R.string.nav_flash),
            stringResource(R.string.deploy_subtitle),
            Screen.Flash,
        ),
        UnifiedSearchResult(
            stringResource(R.string.nav_manage),
            stringResource(R.string.manage_subtitle),
            Screen.Manage,
        ),
        UnifiedSearchResult(
            stringResource(R.string.nav_settings),
            stringResource(R.string.settings_subtitle),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.pref_dark_mode),
            stringResource(R.string.settings_title),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.pref_screen_on),
            stringResource(R.string.pref_screen_on_summary),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.pref_mirror_test_title),
            stringResource(R.string.pref_mirror_test_summary),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.about_repository),
            stringResource(R.string.about_repository_summary),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.about_check_update),
            stringResource(R.string.about_check_update_summary),
            Screen.Settings,
        ),
        UnifiedSearchResult(
            stringResource(R.string.about_license),
            stringResource(R.string.settings_title),
            Screen.Settings,
        ),
    )
    val needle = query.text.trim().lowercase()
    val results = if (needle.isEmpty()) {
        entries
    } else {
        val staticMatches = entries.filter {
            it.title.lowercase().contains(needle) ||
                it.subtitle.lowercase().contains(needle)
        }
        val partitionMatches = partitions
            .filter { it.lowercase().contains(needle) }
            .map { alias ->
                UnifiedSearchResult(
                    title = alias,
                    subtitle = "/dev/block/by-name/$alias",
                    screen = Screen.Partition,
                    detailKey = "Partition#$alias",
                )
            }
        (staticMatches + partitionMatches).take(80)
    }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false),
    ) {
        Box(
            modifier = Modifier.fillMaxSize().padding(horizontal = 28.dp, vertical = 44.dp),
            contentAlignment = Alignment.TopCenter,
        ) {
            Column(
                modifier = Modifier
                    .widthIn(max = 720.dp)
                    .fillMaxWidth()
                    .heightIn(max = 580.dp)
                    .clip(RoundedCornerShape(24.dp))
                    .background(colors.groupedBackground)
                    .padding(16.dp),
            ) {
                // 搜索行换上游 GlasmioSearchBar（批 4）：常开玻璃场+关闭钮，
                // 结果随输入实时过滤，onSearch 无需动作。
                GlasmioSearchBar(
                    query = query,
                    onQueryChange = { query = it },
                    active = true,
                    onActiveChange = {},
                    onClose = onDismiss,
                    placeholder = stringResource(R.string.search_unified_hint),
                    closeContentDescription = stringResource(R.string.search_close),
                    modifier = Modifier.fillMaxWidth(),
                )
                Spacer(Modifier.height(10.dp))
                if (results.isEmpty()) {
                    Text(
                        text = stringResource(R.string.search_no_results),
                        style = GlasmioTheme.typography.bodyMedium,
                        color = colors.secondaryContent,
                        modifier = Modifier.padding(horizontal = 8.dp, vertical = 24.dp),
                    )
                } else {
                    LazyColumn(
                        modifier = Modifier.fillMaxWidth().heightIn(max = 480.dp),
                        verticalArrangement = Arrangement.spacedBy(2.dp),
                    ) {
                        items(results, key = { it.screen.name + "|" + it.title + "|" + it.detailKey }) { result ->
                            Row(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .clip(RoundedCornerShape(12.dp))
                                    .clickable { onResult(result) }
                                    .padding(horizontal = 12.dp, vertical = 11.dp),
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                Column(Modifier.weight(1f)) {
                                    Text(
                                        text = result.title,
                                        style = GlasmioTheme.typography.bodyLarge,
                                        color = colors.content,
                                        fontWeight = FontWeight.Medium,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis,
                                    )
                                    Text(
                                        text = result.subtitle,
                                        style = GlasmioTheme.typography.bodySmall,
                                        color = colors.secondaryContent,
                                        maxLines = 1,
                                        overflow = TextOverflow.Ellipsis,
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
