#include "types.h"
#include "stat.h"
#include "user.h"

#define fork()                                   \
    if((pid = fork()) < 0)                       \
    {                                            \
        printf(1, "[memtest] fork() failed.\n"); \
    }                                            \
    else if(pid == 0)

int main(int argc, char* argv[])
{
    int pid;

    // memstress (pid=4)
    fork()
    {
        char* argv[] = {"memstress", "-n", "31", "-t", "500"};
        exec("memstress", argv);
    }
    sleep(100);

    // memstress (pid=5)
    fork()
    {
        char* argv[] = {"memstress", "-n", "31", "-t", "500"};
        exec("memstress", argv);
    }
    sleep(100);

    // memdump (pid=6)
    fork()
    {
        char* argv[] = {"memdump", "-p", "4"};
        exec("memdump", argv);
    }
    sleep(100);

    // memdump (pid=7)
    fork()
    {
        char* argv[] = {"memdump", "-p", "5"};
        exec("memdump", argv);
    }
    sleep(100);

    for(int i = 0; i < 4; ++i)
    {
        wait();
    }

    // memdump (pid=8)
    fork()
    {
        char* argv[] = {"memdump", "-p", "5"};
        exec("memdump", argv);
    }
    wait();

    exit();
}
