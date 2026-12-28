ENTRY(_start)
SECTIONS {
    . = 0x00100000;
    .text   : { *(.start) *(.text*) *(.glue*) *(.v4_bx) }
    . = ALIGN(0x1000);
    .rodata : { __ro = .; *(.rodata*) LONG(0) }
    . = ALIGN(0x1000);
    .data   : { __data = .; *(.data*) LONG(0) . = ALIGN(4); __data_end = .; }
    .bss    : { *(.bss*) *(COMMON) . = ALIGN(4); __bss_end = .; }
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.ARM.attributes) *(.comment) *(.note*) }
}
