#include "types.h"
#include "defs.h"

int sys_snapshotcreate(void) { return snapshotcreate(); }

int sys_snapshotrollback(void)
{
    int id;

    if(argint(0, &id) < 0)
    {
        return -1;
    }

    return snapshotrollback(id);
}

int sys_snapshotdelete(void)
{
    int id;

    if(argint(0, &id) < 0)
    {
        return -1;
    }

    return snapshotdelete(id);
}
