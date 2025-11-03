// On-disk file system format.
// Both the kernel and user programs use this header file.

#define ROOTINO 1 // root i-number
#define BSIZE 512 // block size

// Disk layout:
// [ boot block | super block | log | inode blocks |
//                                          block heads | data blocks]
//
// mkfs computes the super block and builds an initial file system. The
// super block describes the disk layout:
struct superblock
{
    uint size;       // Size of file system image (blocks)
    uint nblocks;    // Number of data blocks
    uint ninodes;    // Number of inodes.
    uint nlog;       // Number of log blocks
    uint logstart;   // Block number of first log block
    uint inodestart; // Block number of first inode block
    uint bheadstart; // Block number of first free map block
};

#define NDIRECT 12
#define NINDIRECT (BSIZE / sizeof(uint))
#define MAXFILE (NDIRECT + NINDIRECT)

#define DI_WRITABLE 0x1

// On-disk inode structure
struct dinode
{
    uchar type;              // File type
    uchar flags;             // inode flags
    short major;             // Major device number (T_DEV only)
    short minor;             // Minor device number (T_DEV only)
    short nlink;             // Number of links to inode in file system
    uint size;               // Size of file (bytes)
    uint addrs[NDIRECT + 1]; // Data block addresses
};

// Inodes per block.
#define IPB (BSIZE / sizeof(struct dinode))

// Block containing inode i
#define IBLOCK(i, sb) ((i) / IPB + sb.inodestart)

// # of block heads per block
#define BHPB (BSIZE / sizeof(struct bhead))

#define BH_PRESENT 0x1
#define BH_WRITABLE 0x2
#define BH_COW 0x4

struct bhead
{
    uchar flags : 3;  // block flags
    uchar refcnt : 5; // reference count (# of inode targetting this block)
};

// Directory is a file containing a sequence of dirent structures.
#define DIRSIZ 14

struct dirent
{
    ushort inum;
    char name[DIRSIZ];
};
