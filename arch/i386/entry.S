/* Multiboot 1, ELF load addresses. No optional boot services requested. */
.section .multiboot,"a",@progbits
.balign 4
.set HEADER_MAGIC, 0x1badb002
.long HEADER_MAGIC, 0, -HEADER_MAGIC

.section .bss.stack,"aw",@nobits
.balign 16
stack_bottom:
.skip 4096
stack_top:

.section .text.entry,"ax",@progbits
.globl _start
.type _start, @function
_start:
    cli
    cld
    mov $stack_top, %esp
    xor %ebp, %ebp
    sub $8, %esp             /* 16-byte alignment before call */
    push %ebx                /* physical address of boot information */
    push %eax                /* bootloader magic */
    call i386_boot
.globl halt
halt:
    hlt
.globl after_halt
after_halt:
    jmp halt
.size _start, . - _start

.section .note.GNU-stack,"",@progbits
