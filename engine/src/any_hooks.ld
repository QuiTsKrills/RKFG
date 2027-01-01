SECTIONS
{
    . = 0;
    .text : { *(.text.entry) *(.text.allocate) *(.text.main) *(.text.available) *(.text.register) *(.text.dcb) *(.text.cpu) *(.text.submit) *(.text.rate) *(.text.output) *(.text.state) *(.text.state_vrr) *(.text.size) *(.text .text.*) }
    .data : { *(.rodata .rodata.* .data .data.* .bss .bss.* COMMON) }
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }
}
