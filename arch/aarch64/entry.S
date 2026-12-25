/* AAPCS64. Firmware starts the kernel at EL2 on most machines and EL1 on others. */
.bss
.balign 16
stack_bottom:
.skip 16384
stack_top:
.skip 4096
fault_stack_top:

.text
.globl port_start
.balign 4
port_start:
    adrp x1, stack_top
    add x1, x1, :lo12:stack_top
    mov sp, x1
    mov x29, xzr
    mov x30, xzr
    blr x0
halt:
    msr daifset, #15
    wfi
.globl after_halt
after_halt:
    b halt

/* Sixteen 128-byte vectors. All are fatal, so registers need no saving and
 * a fresh stack reports faults even when the interrupted one is unusable. */
.balign 2048
.globl a64_vectors
a64_vectors:
.rept 16
    .balign 128
    b fault
.endr
.balign 128
fault:
    msr spsel, #1
    adrp x0, fault_stack_top
    add x0, x0, :lo12:fault_stack_top
    mov sp, x0
    bl a64_fault
    b halt
