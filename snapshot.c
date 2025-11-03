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
#define NSLOT (NSNAPSHOT / 8)
#define INDEX(id) (id / 8)
#define OFFSET(id) (id % 8)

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

    // beginning of write operations on disk
    begin_op();

    if(dp == NULL) // no snapshot directory
    {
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

        // link inodes
        if(dirlink(dp, ".", dp->inum) < 0 || dirlink(dp, "..", root->inum) < 0 ||
           dirlink(root, "snapshot", dp->inum) < 0)
        {
            panic("snapshotinit: dirlink");
        }
        iupdate(dp);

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

        int max     = -1;
        uint offset = 0;
        struct dirent de;
        // iterate over directory entries
        while(readi(dp, (char*)&de, offset, sizeof(de)) == sizeof(de))
        {
            offset += sizeof(de);

            if(de.inum == 0) // skip if truncated
            {
                continue;
            }
            if(namecmp(de.name, ".") == 0      // link to the directory itself
               || namecmp(de.name, "..") == 0) // link to parent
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
        iunlockput(root);
        iunlockput(dp);

        end_op();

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

    allocator.ids[INDEX(id)] |= 1 << OFFSET(id);

    release(&allocator.lock);

    // inode of directory "/snapshot"
    struct inode* ssroot = namei("/snapshot");
    if(ssroot == NULL) // not initialized?
    {
        panic("snapshotcreate: namei");
    }
    ilock(ssroot);

    // begin write operations on disks
    begin_op();

    // inode of directory "/snapshot/[ID]"
    struct inode* ssdir = ialloc(ssroot->dev, T_DIR);
    if(ssdir == NULL) // no more inode available
    {
        panic("snapshotcreate: ialloc");
    }
    ilock(ssdir);

    // directories are writable
    ssdir->major = ssdir->minor = 0;
    ssdir->nlink                = 2;
    iupdate(ssdir);

    // stringify snapshot ID
    char buf[DIRSIZ];
    itoa(id, buf, 10);
    // link directories
    if(dirlink(ssdir, ".", ssdir->inum) < 0 || dirlink(ssdir, "..", ssroot->inum) < 0 ||
       dirlink(ssroot, buf, ssdir->inum) < 0)
    {
        panic("snapshotcreate: dirlink");
    }

    // iterate over directories/files
    // ip: pointer to inode in disk
    // pp: pointer to parent inode in snapshot directory
    // ssroot: inode number of directory "/snapshot"
    void iterate(struct inode * ip, struct inode * pp, int ssroot)
    {
        struct dirent de;
        uint offset = 0;
        // read entries
        while(readi(ip, (char*)&de, offset, sizeof(de)) == sizeof(de))
        {
            offset += sizeof(de);

            if(de.inum == 0) // skip if truncated
            {
                continue;
            }
            if(namecmp(de.name, ".") == 0     // link to the directory itself
               || namecmp(de.name, "..") == 0 // link to parent
               || de.inum == ssroot)          // skip directory "/snapshot"
            {
                continue;
            }

            // get inode
            struct inode* cp = iget(ip->dev, de.inum);
            if(cp == NULL) // ??
            {
                panic("snapshotcreate: iget");
            }
            ilock(cp);

            if(cp->type == T_DEV) // skip T_DEV
            {
                iunlock(cp);
                continue;
            }

            struct inode* np = ialloc(ip->dev, cp->type);
            if(np == NULL) // no more inode available
            {
                panic("snapshotcreate: ialloc");
            }
            ilock(np);

            // copy metadata
            np->major = cp->major;
            np->minor = cp->minor;
            np->nlink = cp->nlink;
            np->size  = cp->size;
            // link with parent
            if(dirlink(pp, de.name, np->inum) < 0)
            {
                panic("snapshotcreate: dirlink");
            }
            if(cp->type == T_FILE)
            {
                for(uint i = 0; i < NDIRECT; ++i)
                {
                    if(cp->addrs[i] == 0)
                    {
                        continue;
                    }

                    struct buf* bp;
                    struct bhead* hp = breadhead(cp->dev, cp->addrs[i], &bp);
                    // unset WRITABLE flag
                    hp->flags &= ~BH_WRITABLE;
                    // set COW flag
                    hp->flags |= BH_COW;
                    log_write(bp);
                    brelse(bp);
                }
                // share blocks (CoW)
                memmove(np->addrs, cp->addrs, sizeof(cp->addrs));
            }
            iupdate(np);
            if(cp->type == T_DIR)
            {
                // make links
                if(dirlink(np, ".", np->inum) < 0 || dirlink(np, "..", pp->inum) < 0)
                {
                    panic("snapshotcreate: dirlink");
                }
                // recurse
                iterate(cp, np, ssroot);
            }

            iunlock(cp);
            iunlockput(np);
        }
    }

    struct inode* root = namei("/");
    ilock(root);
    iterate(root, ssdir, ssroot->inum);
    iunlock(root);

    iunlockput(ssdir);
    iunlock(ssroot);

    end_op();

    return id;
}

int snapshotrollback(int id)
{
    // TODO: rollback to snapshot
    return 0;
}

int snapshotdelete(int id)
{
    acquire(&allocator.lock);

    if((allocator.ids[INDEX(id)] & (1 << OFFSET(id))) == 0)
    {
        release(&allocator.lock);
        return -1;
    }

    release(&allocator.lock);

    struct inode* ssroot = namei("/snapshot");
    if(ssroot == NULL)
    {
        panic("snapshotdelete: namei");
    }
    ilock(ssroot);

    char name[DIRSIZ];
    itoa(id, name, 10);
    uint offset;
    // get inode of directory "/snapshot/[ID]"
    struct inode* ssdir = dirlookup(ssroot, name, &offset);
    if(ssdir == NULL)
    {
        panic("snapshotdelete: dirlookup");
    }
    ilock(ssdir);

    void iterate(struct inode * ip)
    {
        struct dirent de;
        uint offset = 0;
        // read entries
        while(readi(ip, (char*)&de, offset, sizeof(de)) == sizeof(de))
        {
            offset += sizeof(de);

            if(de.inum == 0) // skip if truncated
            {
                continue;
            }
            if(namecmp(de.name, ".") == 0      // link to the directory itself
               || namecmp(de.name, "..") == 0) // link to parent
            {
                continue;
            }

            // get inode
            struct inode* cp = iget(ip->dev, de.inum);
            if(cp == NULL) // ??
            {
                panic("snapshotdelete: iget");
            }
            ilock(cp);

            if(cp->type == T_DIR)
            {
                // recurse
                iterate(cp);
            }

            // iput() will call itrunc()
            // when cp->valid && cp->nlink == 0
            cp->nlink = 0;
            if(cp->type == T_FILE)
            {
                // TODO: if a block is not shared (no BH_COW), bfree() the block.

                // do not call itrunc() for files
                // instead, invalidate them manually here
                // we already bfree()ed the blocks
                // which are not shared
                cp->type = cp->valid = 0;
            }
            iupdate(cp);
            iunlockput(cp);
        }
    }

    // begin write operations on disks
    begin_op();

    iterate(ssdir);

    // truncate "/snapshot/[ID]"
    ssdir->nlink = 0;
    iupdate(ssdir);
    iunlockput(ssdir);

    // remove link to "/snapshot/[ID]" from the parent directory
    struct dirent de;
    memset(&de, 0, sizeof(de));
    if(writei(ssroot, (char*)&de, offset, sizeof(de)) != sizeof(de))
    {
        panic("snapshotdelete: writei");
    }

    iunlockput(ssroot);

    end_op();

    return 0;
}
