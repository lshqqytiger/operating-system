#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "stddef.h"
#include "signal.h"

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

int sys_setpgid(void)
{
    int pid;
    int pgid;

    if(argint(0, &pid) < 0)
    {
        return -1;
    }
    if(argint(1, &pgid) < 0)
    {
        return -1;
    }

    if(pid < 0 || pgid < 0)
    {
        return -1;
    }

    return setpgid(pid, pgid);
}

// tcsetpgrp is not a syscall in real Linux.
int sys_tcsetpgrp(void)
{
    int pgid;

    if(argint(0, &pgid) < 0)
    {
        return -1;
    }

    if(pgid == 0)
    {
        pgid = myproc()->pgid;
    }

    consolebind(pgid);

    return 0;
}

int sys_signal(void)
{
    int signo;
    char* addr = NULL;

    if(argint(0, &signo) < 0)
    {
        return -1;
    }
    if(argptr(1, &addr, sizeof(void(void))) < 0)
    {
        if(argint(1, (int*)&addr) < 0)
        {
            return -1;
        }
        void (*ptr)(void) = (void (*)(void))addr;
        if(ptr != SIG_DFL && ptr != SIG_IGN)
        {
            return -1;
        }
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
    int eax                    = myproc()->signal_tf.eax;
    *myproc()->tf              = myproc()->signal_tf;
    myproc()->signal_installed = 0;
    return eax;
}
