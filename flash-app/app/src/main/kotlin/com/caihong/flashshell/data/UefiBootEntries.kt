package com.caihong.flashshell.data

/**
 * UEFI 启动项只读解析（批 5）：efivars 变量 = 4 字节属性头 + 数据段；BootOrder
 * 数据段为 u16 小端启动编号序列，Boot#### 数据段为 UTF-16LE 名称。输入来自
 * RootExec 文本通道（<0x80 字节一一解码，NUL 保留为 \u0000），解析处跳过属性头、
 * 去 \u0000；非 ASCII 名（字节 >=0x80）经 UTF-8 解码可能乱码，v1 只读展示容忍，
 * 不崩溃、不伪造。
 */
object UefiBootEntries {
    data class Entry(val label: String, val name: String)

    data class Snapshot(val order: List<Int>, val entries: List<Entry>)

    /** 读取结果：NoRuntime=设备无 UEFI 变量运行时；Failed=读取/授权失败。 */
    sealed interface Read {
        data object Loading : Read
        data object NoRuntime : Read
        data object Failed : Read
        data class Ok(val snapshot: Snapshot) : Read
    }

    private val labelRegex = Regex("Boot[0-9A-Fa-f]{4}")

    /** 解析脚本输出；NOEFIVARS 或空输出返回 null。 */
    fun parse(output: String): Snapshot? {
        val trimmed = output.trim()
        if (trimmed.isEmpty() || trimmed == "NOEFIVARS") return null
        val sections = LinkedHashMap<String, String>()
        var current: String? = null
        for (rawLine in output.lineSequence()) {
            if (rawLine.startsWith("===")) {
                current = rawLine.removePrefix("===").trim()
                sections[current] = ""
            } else if (current != null) {
                sections[current] = sections.getValue(current) + rawLine + "\n"
            }
        }
        var order: List<Int> = emptyList()
        val entries = mutableListOf<Entry>()
        sections.forEach { (label, raw) ->
            when {
                label == "BootOrder" -> order = parseOrder(raw)
                labelRegex.matches(label) -> entries += Entry(label, decodeName(raw))
            }
        }
        return Snapshot(order = order, entries = entries)
    }

    /** BootOrder：去属性头与尾换行，数据段为 u16 LE 对；奇长或乱码=空表。 */
    private fun parseOrder(raw: String): List<Int> {
        val data = raw.removeSuffix("\n").drop(4)
        if (data.length % 2 == 1 || data.any { it.code > 0xFF }) return emptyList()
        val values = mutableListOf<Int>()
        var i = 0
        while (i + 1 < data.length) {
            values += (data[i].code and 0xFF) or ((data[i + 1].code and 0xFF) shl 8)
            i += 2
        }
        return values
    }

    /** Boot####：去属性头、尾换行与 \u0000，trim 空白；ASCII 名直接可读。 */
    private fun decodeName(raw: String): String =
        raw.removeSuffix("\n").drop(4).replace("\u0000", "").trim()
}
