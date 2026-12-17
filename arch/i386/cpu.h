#ifndef NULLCYCLE_I386_CPU_H
#define NULLCYCLE_I386_CPU_H

#define KERNEL_CODE 0x08
#define KERNEL_DATA 0x10

#ifndef __ASSEMBLER__
/* Load the kernel GDT, reload every segment register and install exception gates. */
void i386_cpu_init(void);
#endif

#endif
