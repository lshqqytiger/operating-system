// an user-side interface data structure of pfte
// see page frame table entry in mmu.h for details
struct physmem_info
{
    uint frame_index; // page frame index
    int pid;
    uint start_tick;
};
