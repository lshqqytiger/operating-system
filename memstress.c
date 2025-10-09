#include "types.h"
#include "user.h"
#include "getopt.h"
#include "stdbool.h"
#include "stddef.h"
#include "memory.h"

extern char* optarg;
extern int optopt;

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
                printf(1, "usage: %s -n <N>\n", argv[0]);
                exit();
            }
            option_n = atoi(optarg);
            if(option_n <= 0)
            {
                printf(1, "error: invalid argument for option -n.\n");
                exit();
            }
            break;
        case 't':
            if(optarg == NULL)
            {
                printf(1, "usage: %s -t <ticks>\n", argv[0]);
                exit();
            }
            option_ticks = atoi(optarg);
            if(option_ticks < 0)
            {
                printf(1, "error: invalid argument for option -t.\n");
                exit();
            }
            break;
        case 'w': option_write = true; break;
        case '?':
            printf(1, "error: unknown option: -%c\n", optopt);
            exit();
            break;
        }
    }

    printf(1,
           "[memstress] pid=%d pages=%d hold=%d ticks write=%d\n",
           getpid(),
           option_n,
           option_ticks,
           option_write);

    char* ptr = sbrk(option_n * PGSIZE);

    if(option_write)
    {
        for(int i = 0; i < option_n; ++i)
        {
            *(ptr + i * PGSIZE) = 1;
        }
    }

    sleep(option_ticks);

    exit();
}
