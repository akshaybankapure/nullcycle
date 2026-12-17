/* Test ELFs replace kernel_main. Faults exercise the production entry and IDT. */
.section .text,"ax",@progbits
.globl kernel_main, fault_site
kernel_main:
    std                      /* handler must restore forward string operations */
#ifdef TEST_GP
    mov $0x18, %ax           /* outside the three-entry GDT */
fault_site:
    mov %ax, %ds
#else
fault_site:
    ud2
#endif
    jmp .                    /* returning from a fatal fault must fail the test */
.section .note.GNU-stack,"",@progbits
