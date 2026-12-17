/* Select one entry with ld -e. Only the test ELFs contain these shims. */
.section .text,"ax",@progbits
.globl bad_magic, null_info
bad_magic:
    xor %eax, %eax
    jmp _start
null_info:
    xor %ebx, %ebx
    jmp _start
.section .note.GNU-stack,"",@progbits
