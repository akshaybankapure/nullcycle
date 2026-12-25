/* Microsoft x64 calling convention: rcx, rdx, r8, and 32 bytes of shadow space. */
.bss
.balign 16
stack_bottom:
.skip 16384
stack_top:

.text
.globl x64_load
x64_load:
    lgdt (%rcx)
    lidt (%rdx)
    mov $0x10, %eax
    mov %eax, %ds
    mov %eax, %es
    mov %eax, %ss
    xor %eax, %eax
    mov %eax, %fs
    mov %eax, %gs
    ltr %r8w
    pop %rax                 /* far return reloads CS */
    push $0x08
    push %rax
    lretq

.globl port_start
port_start:
    cld
    lea stack_top(%rip), %rsp
    xor %ebp, %ebp
    sub $32, %rsp
    call *%rcx
halt:
    cli
    hlt
.globl after_halt
after_halt:
    jmp halt

/* One 16-byte stub per vector. Vectors without a CPU error push zero. */
.balign 16
.globl x64_vectors
x64_vectors:
.set n, 0
.rept 32
    .balign 16
    .if !((n == 8) || (n >= 10 && n <= 14) || (n == 17) || (n == 21) || (n == 29) || (n == 30))
        push $0
    .endif
    push $n
    jmp fault
    .set n, n + 1
.endr

.balign 16
fault:
    cld
    mov %rsp, %rcx
    and $-16, %rsp
    sub $32, %rsp
    call x64_fault
    jmp halt
