OUTPUT_FORMAT(elf32-i386)
OUTPUT_ARCH(i386)
ENTRY(_start)

PHDRS {
    text PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
}

SECTIONS {
    . = 0x100000;
    .multiboot : { KEEP(*(.multiboot)) } :text
    .text : { *(.text.entry) *(.text .text.*) } :text
    .rodata : { *(.rodata .rodata.*) } :text

    . = ALIGN(4096);
    .data : { *(.data .data.*) } :data
    .bss (NOLOAD) : { *(.bss .bss.*) *(COMMON) } :data
    /DISCARD/ : { *(.comment) *(.note.GNU-stack) }
}
ASSERT(SIZEOF(.multiboot) == 12, "expected one Multiboot v1 header")
ASSERT(_start == 0x10000c, "static gate offsets require entry at 1 MiB + 12")
ASSERT(ADDR(.text) + SIZEOF(.text) <= 0x101000, "bootstrap text must fit first page")
