#include "types.h"
#include "user.h"
#include "physmem.h"
#include "memory.h"
#include "getopt.h"
#include "stdbool.h"
#include "stddef.h"

extern char* optarg;
extern int optopt;

static void usage(char* filename)
{
    printf(STDOUT_FILENO, "usage: %s [-a] [-p PID]\n", filename);
    exit();
}

int main(int argc, char* argv[])
{
    if(argc == 1)
    {
        usage(argv[0]);
    }

    bool option_all = false;
    int option_pid  = -1;

    char c;
    while((c = getopt(argc, argv + 1, "ap:")) > 0)
    {
        switch(c)
        {
        case 'a': option_all = true; break;
        case 'p':
            if(optarg == NULL)
            {
                usage(argv[0]);
            }
            option_pid = atoi(optarg);
            if(option_pid <= 0)
            {
                printf(STDERR_FILENO, "error: invalid argument for option -p.\n");
                exit();
            }
            break;
        case '?': usage(argv[0]); break;
        }
    }

    static struct physmem_info infos[NPFTENTRIES];
    int num_infos = dump_physmem_info(infos, NPFTENTRIES);
    if(num_infos != NPFTENTRIES)
    {
        printf(STDERR_FILENO, "[memdump] dump_physmem_info failed.\n");
        exit();
    }

    printf(STDOUT_FILENO, "[memdump] pid=%d\n", getpid());
    printf(STDOUT_FILENO, "[frame#]\t[alloc]\t[pid]\t[start_tick]\n");
    for(int i = 0; i < num_infos; ++i)
    {
        if(!option_all &&       // if -a is specified, skip validation
           (infos[i].pid < 0 || // skip the page frames that are not allocated
            (option_pid != -1 && infos[i].pid != option_pid))) // pid filter if -p is specified
        {
            continue;
        }

        printf(STDOUT_FILENO,
               "%d\t\t%d\t%d\t%d\n",
               infos[i].frame_index,
               infos[i].pid < 0 ? 0 : 1,
               infos[i].pid,
               infos[i].start_tick);
    }

    exit();
}
