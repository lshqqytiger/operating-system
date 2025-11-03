#include "types.h"
#include "defs.h"
#include "param.h"
#include "x86.h"
#include "mmu.h"
#include "proc.h"
#include "stat.h"
#include "fs.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "stddef.h"

//         7654 3210
// slot: 0b0000_0000
#define NSLOT (NSNAPSHOT / sizeof(uchar))
#define INDEX(id) (id / sizeof(uchar))
#define OFFSET(id) (id % sizeof(uchar))

struct
{
    struct spinlock lock;
    uchar ids[NSLOT];
    int free;
} allocator; // snapshot ID allocator

void snapshotinit(void)
{
    // initialize allocator lock
    initlock(&allocator.lock, "ssallocator");

    // get root inode
    struct inode* root = namei("/");
    if(root == NULL)
    {
        panic("snapshotinit: namei");
    }
    // acquire lock on root(/) directory
    ilock(root);

    // get snapshot directory inode
    struct inode* dp = dirlookup(root, "snapshot", NULL);
    if(dp == NULL) // no snapshot directory
    {
        // beginning of write operations on disk
        begin_op();

        // allocate new directory inode
        dp = ialloc(root->dev, T_DIR);
        if(dp == NULL)
        {
            panic("snapshotinit: ialloc");
        }
        // acquire lock on the inode
        ilock(dp);

        // set up the inode
        dp->major = dp->minor = 0;
        dp->nlink             = 2;
        iupdate(dp);

        // link inodes
        if(dirlink(dp, ".", dp->inum) < 0 || dirlink(dp, "..", root->inum) < 0 ||
           dirlink(root, "snapshot", dp->inum) < 0)
        {
            panic("snapshotinit: dirlink");
        }

        allocator.free = 0;

        // release locks
        iunlockput(root);
        iunlockput(dp);

        end_op();

        // acquire allocator lock and fill zeros
        acquire(&allocator.lock);
        memset(allocator.ids, 0, sizeof(allocator.ids));
    }
    else
    {
        // we cannot sleep (I/O) while holding allocator lock!!
        // make temporary buffer and copy onto allocator.ids
        uchar ids[NSLOT] = {
            0,
        };

        // acquire lock on snapshot directory
        ilock(dp);

        int max    = -1;
        int offset = 0;
        struct dirent de;
        // iterate over directory entries
        while(readi(dp, (char*)&de, offset, sizeof(de)) == sizeof(de))
        {
            offset += sizeof(de);

            if(de.inum == 0)
            {
                continue;
            }
            if((de.name[0] == '.' &&
                (de.name[1] == '\0'                             // link to the directory itself
                 || (de.name[1] == '.' && de.name[2] == '\0'))) // link to parent
            )
            {
                continue;
            }

            int id = atoi(de.name);
            if(max < id && id != NSNAPSHOT - 1)
            {
                max = id;
            }
            ids[INDEX(id)] |= 1 << OFFSET(id);
        }
        allocator.free = max + 1;

        // release locks
        iunlock(root);
        iunlock(dp);

        // acquire allocator lock and move ids array
        acquire(&allocator.lock);
        memmove(allocator.ids, ids, sizeof(ids));
    }

    release(&allocator.lock);
}

int snapshotcreate(void)
{
    acquire(&allocator.lock);

    int id = allocator.free;
    if(id < 0) // reached system limitation
    {
        release(&allocator.lock);
        return -1;
    }

    // if there is no available id, set free = -1
    allocator.free = -1;
    // find next available id
    // iterate in order 77, 78, 79, ..., 127, 0, 1, 2, ..., 76
    for(int n = id + 1; n < id + NSNAPSHOT - 1; ++n)
    {
        int id = n % NSNAPSHOT;
        if((allocator.ids[INDEX(id)] & (1 << OFFSET(id))) == 0) // found available id
        {
            allocator.free = id;
            break;
        }
    }

    release(&allocator.lock);

    // TODO: change inode to read-only, create new file pointing to the inode
    // and allocate new inode for the existing file

    return id;
}

int snapshotrollback(int id)
{
    // TODO: rollback to snapshot
    return 0;
}

int snapshotdelete(int id)
{
    // TODO: delete snapshot
    return 0;
}
