.section .rodata
.balign 16
.globl rkfgData
.hidden rkfgData
rkfgData:
.incbin "out/app.bin"
.section .note.GNU-stack,"",@progbits
