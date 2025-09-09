#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"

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

int sys_shutdown(void)
{
    outw(0x604, 0x2000);
    return 0;
}

int sys_hello_number(void)
{
    int n;
    if(argint(0, &n) < 0)
    {
        return -1;
    }
    cprintf("Hello, xv6! Your number is %d\n", n);
    return n * 2;
}

int sys_get_procinfo(void)
{
    int pid;
    char* uaddr;
    struct proc* p;
    struct procinfo info;

    if(argint(0, &pid) < 0) // fetch the first argument of get_procinfo()
    {
        return -1;
    }
    if(argptr(1, &uaddr, sizeof(struct procinfo)) < 0) // fetch the second argument of get_procinfo()
    {
        return -1;
    }

    // call pget() or myproc()
    p = pid > 0 ? pget(pid) : myproc();
    if(p == NULL // not found
            || p->state == UNUSED) // process is in UNUSED state
    {
        return -1;
    }

    // copy values from struct proc into struct procinfo
    info.pid   = p->pid;
    info.ppid  = p->parent == NULL ? 0 : p->parent->pid;
    info.state = p->state;
    info.sz    = p->sz;
    memmove(info.name, p->name, sizeof(p->name));

    // copy struct procinfo to user memory
    if(copyout(myproc()->pgdir, (uint)uaddr, (void*)&info, sizeof(info)) < 0)
    {
        return -1;
    }

    return 0;
}
