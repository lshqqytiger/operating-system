#include "types.h"
#include "user.h"
#include "stddef.h"

int main(int argc, char* argv[])
{
    if(argc != 2)
    {
        printf(STDOUT_FILENO, "usage: %s [ID]\n", argv[0]);
        exit();
    }

    int id = atoi(argv[1]);
    if(snapshot_rollback(id) < 0)
    {
        printf(STDOUT_FILENO, "failed to restore snapshot #%d\n", id);
        exit();
    }

    printf(STDOUT_FILENO, "restored snapshot #%d.\n", id);

    exit();
}
