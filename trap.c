#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "traps.h"
#include "spinlock.h"
#include "stddef.h"
#include "syscall.h"
#include "signal.h"

// Interrupt descriptor table (shared by all CPUs).
struct gatedesc idt[256];
extern uint vectors[]; // in vectors.S: array of 256 entry pointers
struct spinlock tickslock;
uint ticks;

void tvinit(void)
{
    int i;

    for(i = 0; i < 256; i++)
        SETGATE(idt[i], 0, SEG_KCODE << 3, vectors[i], 0);
    SETGATE(idt[T_SYSCALL], 1, SEG_KCODE << 3, vectors[T_SYSCALL], DPL_USER);

    initlock(&tickslock, "time");
}

void idtinit(void) { lidt(idt, sizeof(idt)); }

// PAGEBREAK: 41
void trap(struct trapframe* tf)
{
    if(tf->trapno == T_SYSCALL)
    {
        if(myproc()->killed)
            exit();

        myproc()->tf = tf;
        syscall();

        if(myproc()->killed)
            exit();

        if(!myproc()->signal_installed)
        {
            for(int i = 0; i < NSIG; ++i)
            {
                if(myproc()->signals[i])
                {
                    if(myproc()->signal_handlers[i] == SIG_DFL)
                    {
                        exit();
                        break;
                    }

                    myproc()->signal_tf        = *tf;
                    myproc()->signal_installed = 1;
                    myproc()->signals[i]       = 0;

                    uchar tramp[7];
                    tramp[0]          = 0xB8;          // mov $imm32, %eax
                    *(uint*)&tramp[1] = SYS_sigreturn; // imm32 = SYS_sigreturn
                    tramp[5]          = 0xCD;          // int $imm8
                    tramp[6]          = T_SYSCALL;     // imm8 = T_SYSCALL

                    uint sp   = tf->esp;
                    uint stub = sp - sizeof(tramp);
                    if(copyout(myproc()->pgdir, stub, tramp, sizeof(tramp)) < 0)
                    {
                        exit();
                        break;
                    }

                    uint ra = stub;
                    sp      = stub - sizeof(ra);
                    if(copyout(myproc()->pgdir, sp, &ra, sizeof(ra)) < 0)
                    {
                        exit();
                        break;
                    }

                    tf->eip = (uint)myproc()->signal_handlers[i];
                    tf->esp = sp;
                    break;
                }
            }
        }
        return;
    }

    switch(tf->trapno)
    {
    case T_IRQ0 + IRQ_TIMER:
        if(cpuid() == 0)
        {
            acquire(&tickslock);
            ticks++;
            wakeup(&ticks);
            release(&tickslock);
        }
        if(mycpu()->lp != NULL && mycpu()->lp->state == SLEEPING) // the process is sleeping
        {
            for(int i = 0; i < NSIG; ++i)
            {
                if(mycpu()->lp->signals[i]) // a signal is pending
                {
                    // make the process runnable (I/O should be interrupted)
                    mycpu()->lp->state = RUNNABLE;
                    break;
                }
            }
        }
        lapiceoi();
        break;
    case T_IRQ0 + IRQ_IDE:
        ideintr();
        lapiceoi();
        break;
    case T_IRQ0 + IRQ_IDE + 1:
        // Bochs generates spurious IDE1 interrupts.
        break;
    case T_IRQ0 + IRQ_KBD:
        kbdintr();
        lapiceoi();
        break;
    case T_IRQ0 + IRQ_COM1:
        uartintr();
        lapiceoi();
        break;
    case T_IRQ0 + 7:
    case T_IRQ0 + IRQ_SPURIOUS:
        cprintf("cpu%d: spurious interrupt at %x:%x\n", cpuid(), tf->cs, tf->eip);
        lapiceoi();
        break;

    case T_PGFLT:
        // #PF second bit 0=read, 1=write
        if(tf->err & 0x2) // write fault
        {
            hndlpgflt();
            break;
        }

    // PAGEBREAK: 13
    default:
        if(myproc() == 0 || (tf->cs & 3) == 0)
        {
            // In kernel, it must be our mistake.
            cprintf("unexpected trap %d from cpu %d eip %x (cr2=0x%x)\n",
                    tf->trapno,
                    cpuid(),
                    tf->eip,
                    rcr2());
            panic("trap");
        }
        // In user space, assume process misbehaved.
        cprintf("pid %d %s: trap %d err %d on cpu %d "
                "eip 0x%x addr 0x%x--kill proc\n",
                myproc()->pid,
                myproc()->name,
                tf->trapno,
                tf->err,
                cpuid(),
                tf->eip,
                rcr2());
        myproc()->killed = 1;
    }

    // Force process exit if it has been killed and is in user space.
    // (If it is still executing in the kernel, let it keep running
    // until it gets to the regular system call return.)
    if(myproc() && myproc()->killed && (tf->cs & 3) == DPL_USER)
        exit();

    // Force process to give up CPU on clock tick.
    // If interrupts were on while locks held, would need to check nlock.
    if(myproc() && myproc()->state == RUNNING && tf->trapno == T_IRQ0 + IRQ_TIMER)
        yield();

    // Check if the process has been killed since we yielded
    if(myproc() && myproc()->killed && (tf->cs & 3) == DPL_USER)
        exit();
}
