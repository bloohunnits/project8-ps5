/* Layout of game_code.so: one executable part, then one read-write part. After MochiBuilder's game.ld (GPL-3.0), but the unwind tables stay. */
PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); dynamic PT_DYNAMIC FLAGS(6); }
SECTIONS {
    .text 0 : ALIGN(0x4000) { QUAD(0xcccccccccccccccc) *(.text .text.*) } : text
    rexguest : ALIGN(16) { __start_rexguest = .; *(rexguest) __stop_rexguest = .; } : text
    .plt : { *(.plt .plt.*) } : text
    . = ALIGN(0x4000);
    .rodata : { *(.rodata .rodata.*) } : data
    .eh_frame : ALIGN(8) { p8_eh_frame = .; KEEP(*(.eh_frame)) } : data
    .p8_eh_end : { LONG(0) LONG(0) } : data
    .data.rel.ro : { *(.data.rel.ro .data.rel.ro.*) } : data
    .got : { *(.got) } : data
    .got.plt : { *(.got.plt) } : data
    .dynsym : { *(.dynsym) } : data
    .gnu.hash : { *(.gnu.hash) } : data
    .hash : { *(.hash) } : data
    .dynstr : { *(.dynstr) } : data
    .rela.dyn : { *(.rela.dyn) } : data
    .rela.plt : { *(.rela.plt) } : data
    .dynamic : { *(.dynamic) } : data : dynamic
    .data : { *(.data .data.*) } : data
    .bss : { *(.bss .bss.*) *(COMMON) } : data
    /DISCARD/ : { *(.eh_frame_hdr .comment .gnu.version* .note* .llvm_jump_table_sizes .rela.llvm_jump_table_sizes .gcc_except_table*) }
}
