/* Test images replace kernel_main. Each fault uses the production vectors. */
.text
.globl kernel_main, fault_site
#ifdef __x86_64__
kernel_main:
    std                      /* the handler must restore forward strings */
#if defined(TEST_gp)
    mov $0x28, %eax          /* first selector outside the GDT */
fault_site:
    mov %eax, %ds
#elif defined(TEST_pf)
    mov $0x00007ffffffff000, %rax
fault_site:
    mov (%rax), %al
#elif defined(TEST_stack)
    mov $0x00007ffffffff000, %rax
    mov %rax, %rsp           /* no usable stack at the time of the fault */
fault_site:
    push %rax
#else
fault_site:
    ud2
#endif
    jmp .                    /* returning from a fatal fault must fail the test */
#else
.balign 4
kernel_main:
#if defined(TEST_pf)
    mov x0, #0x0000fffffffff000
fault_site:
    ldrb w0, [x0]
#elif defined(TEST_stack)
    mov x0, #0x0000fffffffff000
    mov sp, x0
fault_site:
    str x0, [sp, #-16]!
#else
fault_site:
    udf #0
#endif
    b .
#endif
