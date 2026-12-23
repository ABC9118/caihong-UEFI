/* 把代码钉在地址 0：这样 llvm-objcopy -O binary 导出的 blob 偏移 0 就是 _start，
 * code1 才能直接 B 到「请求页槽之后的选择器槽首字节」。
 * 不用 -Ttext（lld 不一定支持），用显式 SECTIONS；同时丢弃非加载段，
 * 免得 .comment/.note 被算进 blob 前置区。
 */
SECTIONS
{
	. = 0;
	.text : {
		*(.text._start)
		*(.text .text.*)
	}
	.rodata : { *(.rodata .rodata.*) }
	.data   : { *(.data .data.*) }
	.bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) }

	/DISCARD/ : {
		*(.comment)
		*(.note*)
		*(.eh_frame*)
		*(.gnu.build.attributes)
		*(.ARM.attributes)
	}
}
