/* SPDX-License-Identifier: GPL-3.0-or-later */
.section .rodata
.macro file name, path
.balign 16
.globl \name, \name\()_end
\name: .incbin "\path"
\name\()_end:
.endm
file programs, "data/network-programs.bin"
file fsr_programs, "data/fsr-programs.bin"
file weights, "data/network-weights.bin"
