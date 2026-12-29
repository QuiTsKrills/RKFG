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
file guard_code, "data/guard.bin"
file guard_third, "data/guard-third.bin"
file guard_thirds, "data/guard-thirds.bin"
