#include "types.h"
#include "user.h"
#include "stddef.h"
#include "physmem.h"

int main(int argc, char* argv[])
{
    if(argc != 2)
    {
        printf(STDOUT_FILENO, "usage: %s [PADDR]\n", argv[0]);
        exit();
    }

    int radix = 10;
    if(argv[1][0] == '0' && argv[1][1] == 'x' && argv[1][2] != '\0')
    {
        argv[1] += 2;
        radix = 16;
    }

    uint pa = strtoi(argv[1], NULL, radix);
    struct vlist list[8];
    int len = phys2virt(pa, list, 8);
    printf(STDOUT_FILENO, "[pfind] pa=%p\n", pa);
    for(int i = 0; i < len; ++i)
    {
        printf(STDOUT_FILENO,
               "pid=%d, vpn=%#5x, flags=%3x\n",
               list[i].pid,
               list[i].vpn,
               list[i].flags);
    }

    exit();
}
