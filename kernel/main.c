#include "boot.h"

void kernel_main(void)
{
    static const char greeting[] = "NullCycle: kernel entered\n";
    platform_write(greeting, sizeof greeting - 1);
}
