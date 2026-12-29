SECTIONS
{
    . = 0;
    .text : { *(.text.entry) *(.text.hook_pad) *(.text.hook_rate) *(.text .text.*) }
    .data : { *(.rodata .rodata.* .data .data.* .bss .bss.* COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}
