// see page frame table entry in mmu.h
struct physmem_info
{
    uint frame_index; // page frame index
    int pid;
    uint start_tick;
};
