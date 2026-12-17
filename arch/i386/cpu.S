/* Flat GDT and exception entry stubs. External interrupts stay masked. */
#include "cpu.h"

.section .rodata,"a",@progbits
.balign 8
/* Accessed bits are preset so the CPU never writes to this table. */
gdt:
    .quad 0
    .quad 0x00cf9b000000ffff     /* ring 0 code, base 0, 4 GiB, 32-bit */
    .quad 0x00cf93000000ffff     /* ring 0 data, base 0, 4 GiB, 32-bit */
gdt_end:
.balign 2
gdt_pointer:
    .word gdt_end - gdt - 1
    .long gdt

.section .text,"ax",@progbits
.globl i386_load_gdt
.type i386_load_gdt, @function
i386_load_gdt:
    lgdt gdt_pointer
    ljmp $KERNEL_CODE, $1f
1:  mov $KERNEL_DATA, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    mov %ax, %ss
    ret
.size i386_load_gdt, . - i386_load_gdt

/* Vectors 8, 10-14, 17, 21, 29 and 30 push an error code; the rest get a zero. */
.macro stub vector
trap_stub_\vector:
.if (\vector == 8) || (\vector >= 10 && \vector <= 14) || (\vector == 17) || \
    (\vector == 21) || (\vector == 29) || (\vector == 30)
.else
    push $0
.endif
    push $\vector
    jmp trap_common
.endm

.irp v, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    stub \v
.endr

/* Frame: vector, error, eip, cs, eflags. The handler never returns to the faulting code. */
trap_common:
    mov %esp, %eax
    and $-16, %esp
    sub $12, %esp
    push %eax
    call i386_trap
    jmp halt
.size trap_common, . - trap_common

.section .rodata,"a",@progbits
.balign 4
.globl i386_trap_stubs
i386_trap_stubs:
.irp v, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    .long trap_stub_\v
.endr

.section .note.GNU-stack,"",@progbits
