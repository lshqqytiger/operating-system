#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "physmem.h"
#include "stdbool.h"

int sys_fork(void) { return fork(); }

int sys_exit(void)
{
    exit();
    return 0; // not reached
}

int sys_wait(void) { return wait(); }

int sys_kill(void)
{
    int pid;

    if(argint(0, &pid) < 0)
        return -1;
    return kill(pid);
}

int sys_getpid(void) { return myproc()->pid; }

int sys_sbrk(void)
{
    int addr;
    int n;

    if(argint(0, &n) < 0)
        return -1;
    addr = myproc()->sz;
    if(growproc(n) < 0)
        return -1;
    return addr;
}

int sys_sleep(void)
{
    int n;
    uint ticks0;

    if(argint(0, &n) < 0)
        return -1;
    acquire(&tickslock);
    ticks0 = ticks;
    while(ticks - ticks0 < n)
    {
        if(myproc()->killed)
        {
            release(&tickslock);
            return -1;
        }
        for(int i = 0; i < NSIG; ++i)
        {
            if(myproc()->signals[i]) // a signal is pending
            {
                // interrupt sleep
                release(&tickslock);
                return -1;
            }
        }
        sleep(&ticks, &tickslock);
    }
    release(&tickslock);
    return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int sys_uptime(void)
{
    uint xticks;

    acquire(&tickslock);
    xticks = ticks;
    release(&tickslock);
    return xticks;
}

int sys_signal(void)
{
    int signo;
    char* addr;

    if(argint(0, &signo) < 0)
    {
        return -1;
    }
    if(argptr(1, &addr, sizeof(void(void))))
    {
        return -1;
    }

    if(signo >= NSIG)
    {
        return -1;
    }

    myproc()->signal_handlers[signo] = (void (*)(void))addr;

    return 0;
}

int sys_sigreturn(void)
{
    *myproc()->tf              = myproc()->signal_tf;
    myproc()->signal_installed = 0;
    return 0;
}

int sys_dump_physmem_info(void)
{
    char* addr;
    int max_entries;

    if(argptr(0, &addr, sizeof(struct physmem_info)) < 0)
    {
        return -1;
    }
    if(argint(1, &max_entries) < 0)
    {
        return -1;
    }

    if(max_entries > NPFTENTRIES)
    {
        max_entries = NPFTENTRIES;
    }

    int callback(struct pfte * pfte, int idx, void* args)
    {
        uint addr       = (uint)((void**)args)[0];
        int max_entries = *(int*)((void**)args)[1];

        struct physmem_info buffer;
        buffer.frame_index = idx;
        buffer.pid         = pfte->pid;
        buffer.start_tick  = pfte->start_tick;

        if(copyout(myproc()->pgdir, addr + idx * sizeof(buffer), &buffer, sizeof(buffer)) < 0)
        {
            return -1;
        }

        if(idx == max_entries - 1)
        {
            return -1;
        }

        return 0;
    }

    void* args[] = {addr, &max_entries};
    kdump(callback, args);

    return max_entries;
}

int sys_vtop(void)
{
    uint va;
    char* pa_out;
    char* flags_out;

    if(argint(0, (int*)&va) < 0)
    {
        return -1;
    }
    if(argptr(1, &pa_out, sizeof(uint)) < 0)
    {
        return -1;
    }
    if(argptr(2, &flags_out, sizeof(uint)) < 0)
    {
        return -1;
    }

    uint pa;
    uint flags;
    sw_vtop(myproc()->pgdir, va, &pa, &flags);

    if(copyout(myproc()->pgdir, (uint)pa_out, &pa, sizeof(pa)) < 0)
    {
        return -1;
    }
    if(copyout(myproc()->pgdir, (uint)flags_out, &flags, sizeof(flags)) < 0)
    {
        return -1;
    }

    return 0;
}

int sys_phys2virt(void)
{
    uint pa;
    char* out;
    int max;

    if(argint(0, (int*)&pa) < 0)
    {
        return -1;
    }
    if(argint(2, &max) < 0)
    {
        return -1;
    }
    if(argptr(1, &out, sizeof(struct vlist) * max) < 0)
    {
        return -1;
    }

    int callback(struct ipte * ipte, uint pfn, int flags, void* args)
    {
        int* num_entries   = (int*)((void**)args)[1];
        struct vlist* item = (struct vlist*)((void**)args)[0] + *num_entries;
        int max            = *(int*)((void**)args)[2];

        item->pfn   = pfn;
        item->pid   = ipte->proc->pid;
        item->vpn   = ipte->vpn;
        item->flags = flags;

        if(++*num_entries == max)
        {
            return -1;
        }

        return 0;
    }

    struct vlist list[max];

    int num_entries = 0;
    void* args[]    = {list, &num_entries, &max};
    iptlookup(pa, callback, args);

    for(int i = 0; i < num_entries; ++i)
    {
        list[i].refcnt = num_entries;
    }

    if(copyout(myproc()->pgdir, (uint)out, list, sizeof(struct vlist) * num_entries) < 0)
    {
        return -1;
    }

    return num_entries;
}
