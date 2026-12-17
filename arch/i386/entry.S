/* Multiboot v1, fixed physical addresses. No optional loader services. */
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
    /* Keep EAX and EBX intact until C validates the handoff. */
    lgdt gdt_ptr
    ljmp $0x08, $1f
1:  mov $0x10, %dx
    mov %dx, %ds
    mov %dx, %es
    mov %dx, %fs
    mov %dx, %gs
    mov %dx, %ss
    mov $stack_top, %esp
    lidt idt_ptr
    xor %ebp, %ebp
    sub $8, %esp             /* 16-byte alignment before call */
    push %ebx
    push %eax
    call i386_boot
halt:
    hlt
.globl after_halt
after_halt:
    jmp halt
.size _start, . - _start

.section .rodata.tables,"a",@progbits
.balign 8
gdt:
    .quad 0
    .quad 0x00cf9b000000ffff   /* flat ring 0 code, accessed */
    .quad 0x00cf93000000ffff   /* flat ring 0 data, accessed */
gdt_end:
idt:
.macro gate n, cpu_error=0
    /* The linker asserts _start == 0x10000c and all stubs fit one page.
     * Assemble the split offsets here, with no runtime IDT construction. */
    .word (vector_\n - _start) + 12, 0x08, 0x8e00, 0x10
    .pushsection .text.entry,"ax",@progbits
vector_\n:
    .if !\cpu_error
        push $0
    .endif
    push $\n
    jmp fault
    .popsection
.endm

.irp n,0,1,2,3,4,5,6,7
    gate \n
.endr
gate 8,1
gate 9
.irp n,10,11,12,13,14
    gate \n,1
.endr
gate 15
/* Center the common entry to keep each branch within rel8 reach. */
.pushsection .text.entry,"ax",@progbits
/* No resumption: normalize CPU frames to vector, error, EIP, CS, EFLAGS.
 * Align a fresh call frame below the saved state, even for a fault mid-call. */
fault:
    cld
    mov %esp, %eax
    and $-16, %esp
    sub $12, %esp
    push %eax
    call i386_fault
    jmp halt

.popsection
gate 16
gate 17,1
gate 18
gate 19
gate 20
gate 21,1
.irp n,22,23,24,25,26,27,28
    gate \n
.endr
gate 29,1
gate 30,1
gate 31
idt_end:
gdt_ptr:
    .word gdt_end - gdt - 1
    .long gdt
idt_ptr:
    .word idt_end - idt - 1
    .long idt

.section .note.GNU-stack,"",@progbits
