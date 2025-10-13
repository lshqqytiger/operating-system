#include "types.h"
#include "user.h"
#include "stddef.h"
#include "memory.h"

uchar glo[PGSIZE];

int main(int argc, char* argv[])
{
    if(argc > 3)
    {
        printf(STDERR_FILENO, "usage: %s [-f]\n", argv[0]);
        exit();
    }

    static uchar stt[PGSIZE];
    int stk    = 0;
    uchar* hpp = malloc(sizeof(uchar) * PGSIZE);

    printf(STDOUT_FILENO, "pa\t\tva\n");

    uint pa;
    vtop((uint)glo, &pa, NULL);
    printf(STDOUT_FILENO, "%p -> %p\n", pa, glo);

    vtop((uint)stt, &pa, NULL);
    printf(STDOUT_FILENO, "%p -> %p\n", pa, stt);

    vtop((uint)&stk, &pa, NULL);
    printf(STDOUT_FILENO, "%p -> %p\n", pa, &stk);

    vtop((uint)hpp, &pa, NULL);
    printf(STDOUT_FILENO, "%p -> %p\n", pa, hpp);

    if(strcmp(argv[1], "-f") == 0)
    {
        fork();
    }

    for(;;)
        ;
}
