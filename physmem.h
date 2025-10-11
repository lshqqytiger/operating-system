// an user-side interface data structure of pfte
// see page frame table entry in mmu.h for details
struct physmem_info
{
    uint frame_index; // page frame index
    int pid;
    uint start_tick;
};

// an user-side interface data structure of ipte
// see inverted page table entry in mmu.h
struct vlist
{
    uint pfn;      // page frame number
    int pid;       // owner pid
    uint vpn;      // mapped virtual page number
    ushort flags;  // page flags
    ushort refcnt; // # of reference
};
