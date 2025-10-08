#include "types.h"
#include "user.h"
#include "physmem.h"
#include "getopt.h"
#include "stdbool.h"
#include "stddef.h"

extern char* optarg;
extern int optopt;

int main(int argc, char* argv[])
{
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
                printf(1, "usage: %s -p <PID>\n", argv[0]);
                exit();
            }
            option_pid = atoi(optarg);
            if(option_pid <= 0)
            {
                printf(1, "error: invalid argument for option -p.\n");
                exit();
            }
            break;
        case '?':
            printf(1, "error: unknown option: -%c\n", optopt);
            exit();
            break;
        }
    }

    printf(1, "[memdump] pid=%d\n", getpid());

    struct physmem_info* infos = malloc(sizeof(struct physmem_info) * 60000);

    int num_infos = dump_physmem_info(infos, 60000);
    printf(1, "[frame#]\t[alloc]\t[pid]\t[start_tick]\n");
    for(int i = 0; i < num_infos; ++i)
    {
        if(!option_all && (infos[i].pid < 0 || (option_pid != -1 && infos[i].pid != option_pid)))
        {
            continue;
        }

        printf(1,
               "%d\t%d\t%d\t%d\n",
               infos[i].frame_index,
               infos[i].pid < 0 ? 0 : 1,
               infos[i].pid,
               infos[i].start_tick);
    }

    exit();
}
