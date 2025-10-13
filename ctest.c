#include "types.h"
#include "user.h"
#include "stddef.h"
#include "physmem.h"

#define fork()                                           \
    if((pid = fork()) < 0)                               \
    {                                                    \
        printf(STDOUT_FILENO, "[ctest] fork failed.\n"); \
        exit();                                          \
    }                                                    \
    else if(pid == 0)

uint v2p(void* va)
{
    uint pa;
    uint flags;
    if(vtop((uint)va, &pa, &flags) < 0)
    {
        printf(STDERR_FILENO, "vtop failed.\n");
        exit();
    }
    printf(STDOUT_FILENO, "(vtop) va=%p, pa=%p, flags=%#3x\n", va, pa, flags);
    return pa;
}

void check(uint pa)
{
    struct vlist list[8];
    int len = phys2virt(pa, list, 8);
    printf(STDOUT_FILENO, "(phys2virt) pa=%p\n", pa);
    for(int i = 0; i < len; ++i)
    {
        printf(STDOUT_FILENO,
               "\tpid=%d, vpn=%#5x, flags=%#3x\n",
               list[i].pid,
               list[i].vpn,
               list[i].flags);
    }
}

int glo = 0;

int main()
{
    uint pa_glo = v2p(&glo);
    uint pa_saved;

    int p[2];
    pipe(p);

    int pid;
    fork()
    {
        printf(STDOUT_FILENO,
               "child process spawned (pid=%d)\nbefore write by child (glo=%d)\n",
               getpid(),
               glo);
        close(p[0]);
        v2p(&glo);
        check(pa_glo);
        glo      = 1;
        pa_saved = pa_glo;
        printf(STDOUT_FILENO, "after write by child (glo=%d)\n", glo);
        pa_glo = v2p(&glo);
        check(pa_glo);
        check(pa_saved);
        sleep(100);
        printf(p[1], "%8x", pa_glo);
        printf(STDOUT_FILENO, "child process exiting\n");
        exit();
    }

    close(p[1]);

    wait();

    char buf[9];
    if(read(p[0], buf, sizeof(buf) - 1) == sizeof(buf) - 1)
    {
        buf[8]  = '\0';
        uint pa = strtoi(buf, NULL, 16);
        check(pa);
    }

    printf(STDOUT_FILENO, "before write by parent (glo=%d)\n", glo);
    check(pa_glo);
    glo      = 2;
    pa_saved = pa_glo;
    printf(STDOUT_FILENO, "after write by parent (glo=%d)\n", glo);
    pa_glo = v2p(&glo);
    check(pa_glo);
    check(pa_saved);

    exit();
}
