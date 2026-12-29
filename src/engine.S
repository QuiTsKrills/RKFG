.section .rodata
.balign 16
.globl rkfgEngine
.hidden rkfgEngine
rkfgEngine:
.incbin "out/engine/engine.z"
.globl rkfgEngineEnd
.hidden rkfgEngineEnd
rkfgEngineEnd:
.section .note.GNU-stack,"",@progbits
