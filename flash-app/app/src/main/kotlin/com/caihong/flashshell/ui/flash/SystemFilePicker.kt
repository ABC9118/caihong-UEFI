package com.caihong.flashshell.ui.flash

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import com.caihong.flashshell.engine.PickedFile
import android.content.Context
import java.io.File

/**
 * 系统文件管理器选择（ActivityResultContracts.OpenDocument）：所有路径输入都走这里，
 * 不再让用户手填路径。选中后由 [PickedFile.copyTo] 复制到应用私有目录再交给引擎。
 */
@Composable
fun rememberSystemFilePicker(onPicked: (Uri) -> Unit): () -> Unit {
    val launcher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onPicked(uri)
    }
    return { launcher.launch(arrayOf("*/*")) }
}

/** 把选中的 document 复制到应用私有目录；后缀不符返回错误串（null=通过）。 */
fun pickCopyToPrivate(
    context: Context,
    uri: Uri,
    destDir: File,
    expectSuffixes: List<String>,
): File {
    val name = PickedFile.displayName(context, uri)
    if (expectSuffixes.isNotEmpty() && expectSuffixes.none { name.lowercase().endsWith(it) }) {
        error("需要 ${expectSuffixes.joinToString("/")} 文件，所选为「$name」")
    }
    return PickedFile.copyTo(context, uri, destDir)
}
