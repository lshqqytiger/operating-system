#include "types.h"
#include "user.h"
#include "stdbool.h"
#include "stddef.h"
#include "memory.h"

static void usage(char* filename)
{
    printf(STDOUT_FILENO, "usage: %s [-n pages] [-t ticks] [-w]\n", filename);
    exit();
}

int main(int argc, char* argv[])
{
    int option_n      = 10;
    int option_ticks  = 200;
    bool option_write = false;

    for(int i = 1; i < argc; ++i)
    {
        if(argv[i][0] != '-')
        {
            usage(argv[0]);
        }

        if(argv[i][1] == 'n' && argv[i][2] == '\0')
        {
            option_n = atoi(argv[++i]);
            if(option_n <= 0)
            {
                printf(STDERR_FILENO, "error: invalid argument for option -n.\n");
                exit();
            }
        }
        else if(argv[i][1] == 't' && argv[i][2] == '\0')
        {
            option_ticks = atoi(argv[++i]);
            if(option_ticks < 0)
            {
                printf(STDERR_FILENO, "error: invalid argument for option -t.\n");
                exit();
            }
        }
        else if(argv[i][1] == 'w' && argv[i][2] == '\0')
        {
            option_write = true;
        }
        else
        {
            usage(argv[0]);
        }
    }

    int pid = getpid();
    printf(STDOUT_FILENO,
           "[memstress] pid=%d pages=%d hold=%d ticks write=%d\n",
           pid,
           option_n,
           option_ticks,
           option_write);

    char* ptr = sbrk(option_n * PGSIZE);
    if(ptr == nilptr)
    {
        printf(STDOUT_FILENO, "[memstress] sbrk failed.\n");
        exit();
    }

    if(option_write)
    {
        for(int i = 0; i < option_n; ++i)
        {
            *(ptr + i * PGSIZE) = (char)(i & 0xFF);
        }
    }

    sleep(option_ticks);

    printf(STDOUT_FILENO, "[memstress] pid=%d done\n", pid);

    exit();
}
