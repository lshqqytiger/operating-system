#include "types.h"
#include "user.h"
#include "stddef.h"

int main(int argc, char* argv[])
{
    if(argc != 2)
    {
        printf(STDOUT_FILENO, "usage: %s [ADDR]\n", argv[0]);
        exit();
    }

    int radix = 10;
    if(argv[1][0] == '0' && argv[1][1] == 'x' && argv[1][2] != '\0')
    {
        argv[1] += 2;
        radix = 16;
    }

    uint va = strtoi(argv[1], NULL, radix);
    uint pa;
    uint flags;
    if(vtop((void*)va, &pa, &flags) < 0)
    {
        printf(STDERR_FILENO, "[vtop] vtop failed.\n");
        exit();
    }
    printf(STDOUT_FILENO, "[vtop] PA=%p, flags=%x, hit/miss=todo\n", pa, flags);

    exit();
}
