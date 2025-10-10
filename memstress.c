#include "types.h"
#include "user.h"
#include "getopt.h"
#include "stdbool.h"
#include "stddef.h"
#include "memory.h"

extern char* optarg;
extern int optopt;

static void usage(char* filename)
{
    printf(STDOUT_FILENO, "usage: %s [-n pages] [-t ticks] [-w]\n", filename);
    exit();
}

int main(int argc, char* argv[])
{
    int option_n      = 64;
    int option_ticks  = 200;
    bool option_write = false;

    char c;
    while((c = getopt(argc, argv + 1, "n:t:w")) > 0)
    {
        switch(c)
        {
        case 'n':
            if(optarg == NULL)
            {
                usage(argv[0]);
            }
            option_n = atoi(optarg);
            if(option_n <= 0)
            {
                printf(STDERR_FILENO, "error: invalid argument for option -n.\n");
                exit();
            }
            break;
        case 't':
            if(optarg == NULL)
            {
                usage(argv[0]);
            }
            option_ticks = atoi(optarg);
            if(option_ticks < 0)
            {
                printf(STDERR_FILENO, "error: invalid argument for option -t.\n");
                exit();
            }
            break;
        case 'w': option_write = true; break;
        case '?': usage(argv[0]); break;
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
