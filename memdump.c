#include "types.h"
#include "user.h"
#include "physmem.h"

int main(int argc, char* argv[])
{
    printf(1, "[memdump] pid=%d\n", getpid());

    struct physmem_info* infos = malloc(sizeof(struct physmem_info) * 60000);

    int num_infos = dump_physmem_info(infos, 60000);
    printf(1, "[frame#]\t[alloc]\t[pid]\t[start_tick]\n");
    for(int i = 0; i < num_infos; ++i)
    {
        if(infos[i].pid < 0)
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
