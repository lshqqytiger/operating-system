#include "types.h"
#include "x86.h"

int sys_shutdown(void)
{
    outw(0x604, 0x2000);
    return 0;
}
