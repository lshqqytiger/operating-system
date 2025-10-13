#include "param.h"
#include "types.h"
#include "defs.h"
#include "x86.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "elf.h"
#include "spinlock.h"
#include "stddef.h"
#include "stdbool.h"

extern char data[]; // defined by kernel.ld
pde_t* kpgdir;      // for use in scheduler()

// inverted page table
static struct
{
    struct spinlock lock;
    struct ipte* entries[NPAGEFRAMES];
    struct ipte nodes[NIPTENTRIES];
    struct ipte* free; // pointer to free node
} iptable;

// software-based translation look-aside buffer
static struct
{
    struct spinlock lock;
    struct tlbe entries[NTLB];
    uint num_lookups; // total # of lookups on TLB
    uint num_hits;    // total # of TLB hits
} tlb;

// Set up CPU's kernel segment descriptors.
// Run once on entry on each CPU.
void seginit(void)
{
    struct cpu* c;

    // Map "logical" addresses to virtual addresses using identity map.
    // Cannot share a CODE descriptor for both kernel and user
    // because it would have to have DPL_USR, but the CPU forbids
    // an interrupt from CPL=0 to DPL=3.
    c                 = &cpus[cpuid()];
    c->gdt[SEG_KCODE] = SEG(STA_X | STA_R, 0, 0xffffffff, 0);
    c->gdt[SEG_KDATA] = SEG(STA_W, 0, 0xffffffff, 0);
    c->gdt[SEG_UCODE] = SEG(STA_X | STA_R, 0, 0xffffffff, DPL_USER);
    c->gdt[SEG_UDATA] = SEG(STA_W, 0, 0xffffffff, DPL_USER);
    lgdt(c->gdt, sizeof(c->gdt));
}

// initialize software-based TLB and inverted page table
void vminit(void)
{
    initlock(&tlb.lock, "tlb");
    initlock(&iptable.lock, "iptable");

    // software-based TLB init
    acquire(&tlb.lock);

    // invalidate all entries
    for(struct tlbe* p = tlb.entries; p < &tlb.entries[NTLB]; ++p)
    {
        p->pid = -1;
    }

    tlb.num_lookups = 0;
    tlb.num_hits    = 0;

    release(&tlb.lock);

    // inverted page table init
    acquire(&iptable.lock);

    // fill entries with NULL
    memset(iptable.entries, 0, sizeof(struct ipte*) * NPAGEFRAMES);

    // build free list
    iptable.free = NULL;
    for(struct ipte* p = iptable.nodes; p < &iptable.nodes[NIPTENTRIES]; ++p)
    {
        p->proc      = NULL;
        p->next      = iptable.free;
        iptable.free = p;
    }

    release(&iptable.lock);
}

// assume that tlb lock is already acquired before calling tlbget()
// note that tlbget() does not check or validate entry
static struct tlbe* tlbget(int pid, uint vpn)
{
    return &tlb.entries[((vpn << 1) ^ pid) & (NTLB - 1)];
}

// lookup TLB and return (pfn, flags)
static int tlblookup(int pid, uint vpn, uint* pfn, uint* flags)
{
    acquire(&tlb.lock);

    ++tlb.num_lookups;

    struct tlbe* tlbe = tlbget(pid, vpn);
    if(tlbe->pid != pid || tlbe->vpn != vpn) // not found (TLB miss)
    {
        release(&tlb.lock);
        return -1;
    }

    *pfn   = tlbe->pfn;
    *flags = tlbe->flags;
    ++tlb.num_hits;

    release(&tlb.lock);
    return 0;
}

// insert new mapping (pid, vpn) -> (pfn, flags)
static void tlbadd(int pid, uint vpn, uint pfn, uint flags)
{
    acquire(&tlb.lock);

    struct tlbe* tlbe = tlbget(pid, vpn);
    tlbe->pid         = pid;
    tlbe->vpn         = vpn;
    tlbe->pfn         = pfn;
    tlbe->flags       = flags;

    release(&tlb.lock);
}

// invalidate TLB entry (pid, vpn)
static void tlbinvalidate(int pid, uint vpn)
{
    acquire(&tlb.lock);

    tlbget(pid, vpn)->pid = -1;

    release(&tlb.lock);
}

// invalidate TLB entries (pid, *)
void tlbflush(int pid)
{
    acquire(&tlb.lock);

    for(struct tlbe* p = tlb.entries; p < &tlb.entries[NTLB]; ++p)
    {
        if(p->pid == pid)
        {
            p->pid = -1;
        }
    }

    release(&tlb.lock);
}

// export TLB statistics
// see procread() in proc.c
void tlbstat(uint* num_lookups, uint* num_hits)
{
    acquire(&tlb.lock);

    *num_lookups = tlb.num_lookups;
    *num_hits    = tlb.num_hits;

    release(&tlb.lock);
}

// add new entry at inverted page table
static void iptadd(struct proc* proc, uint va, uint pa)
{
    acquire(&iptable.lock);

    if(iptable.free == NULL) // no more free nodes
    {
        panic("iptable is full");
    }

    // make new iptable entry
    struct ipte* ipte = iptable.free;
    iptable.free      = ipte->next;
    ipte->proc        = proc;
    ipte->vpn         = VPN(va);
    ipte->next        = iptable.entries[PFN(pa)];

    // add entry to inverted page table
    iptable.entries[PFN(pa)] = ipte;

    release(&iptable.lock);
}

// assume that lock is already acquired
// pop matching item from inverted page table,
// but DOES NOT free the item
// usage: deallocuvm() / hndlpgflt()
static struct ipte* iptpop(int pid, uint va, uint pa)
{
    if(iptable.entries[PFN(pa)] == NULL) // this physical address has not been added
    {
        return NULL;
    }

    struct ipte* prev = NULL;
    struct ipte* curr = iptable.entries[PFN(pa)];
    uint vpn          = VPN(va);

    while(curr != NULL)
    {
        if(curr->proc->pid != pid || curr->vpn != vpn) // not matched
        {
            prev = curr;
            curr = curr->next;
            continue;
        }

        if(prev == NULL) // first item (at head)
        {
            iptable.entries[PFN(pa)] = curr->next;
        }
        else
        {
            // connect link between prev & next
            prev->next = curr->next;
        }
        break;
    }

    return curr;
}

// Return the address of the PTE in page table pgdir
// that corresponds to virtual address va.  If alloc!=0,
// create any required page table pages.
static pte_t* walkpgdir(pde_t* pgdir, const void* va, bool alloc)
{
    pde_t* pde;
    pte_t* pgtab;

    pde = &pgdir[PDX(va)];
    if((*pde & PTE_P) != 0)
    {
        pgtab = (pte_t*)P2V(PTE_ADDR(*pde));
    }
    else
    {
        if(!alloc || (pgtab = (pte_t*)kalloc()) == NULL)
        {
            return NULL;
        }
        // Make sure all those PTE_P bits are zero.
        memset(pgtab, 0, PGSIZE);
        // The permissions here are overly generous, but they can
        // be further restricted by the permissions in the page table
        // entries, if necessary.
        *pde = V2P(pgtab) | PTE_P | PTE_W | PTE_U;
    }
    return &pgtab[PTX(va)];
}

// iterate over an entry (linked list) of inverted page table
void iptlookup(uint pa, int (*callback)(struct ipte*, uint, int, void*), void* args)
{
    acquire(&iptable.lock);

    uint pfn          = PFN(pa);
    struct ipte* ipte = iptable.entries[pfn];
    while(ipte != NULL)
    {
        pte_t* pte = walkpgdir(ipte->proc->pgdir, (void*)VPBASE(ipte->vpn), false);
        if(pte == NULL)
        {
            panic("malformed inverted page table");
        }
        if(callback(ipte, pfn, PTE_FLAGS(*pte), args) < 0) // early break
        {
            break;
        }
        ipte = ipte->next;
    }

    release(&iptable.lock);
}

// handle write faults (CoW)
void hndlpgflt()
{
    // read virtual address from CR2 register
    uint va = PGROUNDDOWN(rcr2());
    // find page table entry
    pte_t* pte = walkpgdir(myproc()->pgdir, (void*)va, false);
    if(pte == NULL ||         // no corresponding page table entry
       (*pte & PTE_COW) == 0) // this page is not allowed to copy-on-write
    {
        panic("page fault");
    }

    // original page frame address
    uint pa = PTE_ADDR(*pte);
    // allocate new page and copy contents
    char* mem = kalloc();
    if(mem == NULL)
    {
        panic("out of memory");
    }
    memmove(mem, P2V(pa), PGSIZE);

    // new page table entry
    // allow writing & disable CoW
    *pte = V2P(mem) | ((PTE_FLAGS(*pte) | PTE_W) & ~PTE_COW);
    // invalidate TLB entry for va
    invlpg(va);
    // invalidate software-based TLB entry (pid, VPN(va))
    tlbinvalidate(myproc()->pid, VPN(va));

    acquire(&iptable.lock);

    // remove corresponding entry from iptable
    struct ipte* ipte = iptpop(myproc()->pid, va, pa);
    if(ipte == NULL)
    {
        panic("invalid iptable entry");
    }
    // move inverted page table entry
    ipte->next                           = iptable.entries[PFN(PTE_ADDR(*pte))];
    iptable.entries[PFN(PTE_ADDR(*pte))] = ipte;

    if(iptable.entries[PFN(pa)] == NULL) // refcnt == 0
    {
        // free this page
        // since all references are resolved
        kfree(P2V(pa));
    }

    release(&iptable.lock);
}

int sw_vtop(struct proc* proc, uint va, uint* pa_out, uint* pte_flags_out)
{
    uint pfn;
    uint flags;
    if(tlblookup(proc->pid, VPN(va), &pfn, &flags) < 0) // TLB miss
    {
        pde_t pde = proc->pgdir[PDX(va)];
        if(!(pde & PTE_P) ||   // present bit of page directory entry
           (pde & PTE_U) == 0) // permission bit of page directory entry
        {
            return -1;
        }

        pte_t* pgtable = (pte_t*)P2V(PTE_ADDR(pde));
        pte_t pte      = pgtable[PTX(va)];
        if(!(pte & PTE_P) ||   // present bit of page table entry
           (pte & PTE_U) == 0) // permission bit of page table entry
        {
            return -1;
        }

        pfn = PFN(PTE_ADDR(pte));
        // extract flag bits
        flags = PTE_FLAGS(pte);

        // add new TLB entry (pid, vpn) -> pfn
        tlbadd(proc->pid, VPN(va), pfn, flags);
    }

    // construct physical address pfn(20)+offset(12)
    *pa_out = PFBASE(pfn) | VA_OFFSET(va);
    if(pte_flags_out != NULL)
    {
        *pte_flags_out = flags;
    }

    return 0;
}

// Create PTEs for virtual addresses starting at va that refer to
// physical addresses starting at pa. va and size might not
// be page-aligned.
static int mappages(pde_t* pgdir, void* va, uint size, uint pa, int perm)
{
    char *a, *last;
    pte_t* pte;

    a    = (char*)PGROUNDDOWN((uint)va);
    last = (char*)PGROUNDDOWN(((uint)va) + size - 1);
    for(;;)
    {
        if((pte = walkpgdir(pgdir, a, true)) == NULL)
            return -1;
        if(*pte & PTE_P)
            panic("remap");
        *pte = pa | perm | PTE_P;
        if(a == last)
            break;
        a += PGSIZE;
        pa += PGSIZE;
    }
    return 0;
}

// There is one page table per process, plus one that's used when
// a CPU is not running any process (kpgdir). The kernel uses the
// current process's page table during system calls and interrupts;
// page protection bits prevent user code from using the kernel's
// mappings.
//
// setupkvm() and exec() set up every page table like this:
//
//   0..KERNBASE: user memory (text+data+stack+heap), mapped to
//                phys memory allocated by the kernel
//   KERNBASE..KERNBASE+EXTMEM: mapped to 0..EXTMEM (for I/O space)
//   KERNBASE+EXTMEM..data: mapped to EXTMEM..V2P(data)
//                for the kernel's instructions and r/o data
//   data..KERNBASE+PHYSTOP: mapped to V2P(data)..PHYSTOP,
//                                  rw data + free physical memory
//   0xfe000000..0: mapped direct (devices such as ioapic)
//
// The kernel allocates physical memory for its heap and for user memory
// between V2P(end) and the end of physical memory (PHYSTOP)
// (directly addressable from end..P2V(PHYSTOP)).

// This table defines the kernel's mappings, which are present in
// every process's page table.
static struct kmap
{
    void* virt;
    uint phys_start;
    uint phys_end;
    int perm;
} kmap[] = {
    {(void*)KERNBASE, 0, EXTMEM, PTE_W},            // I/O space
    {(void*)KERNLINK, V2P(KERNLINK), V2P(data), 0}, // kern text+rodata
    {(void*)data, V2P(data), PHYSTOP, PTE_W},       // kern data+memory
    {(void*)DEVSPACE, DEVSPACE, 0, PTE_W},          // more devices
};

// Set up kernel part of a page table.
pde_t* setupkvm(void)
{
    pde_t* pgdir;
    struct kmap* k;

    if((pgdir = (pde_t*)kalloc()) == 0)
        return 0;
    memset(pgdir, 0, PGSIZE);
    if(P2V(PHYSTOP) > (void*)DEVSPACE)
        panic("PHYSTOP too high");
    for(k = kmap; k < &kmap[NELEM(kmap)]; k++)
        if(mappages(pgdir, k->virt, k->phys_end - k->phys_start, (uint)k->phys_start, k->perm) < 0)
        {
            freevm(pgdir, myproc()->pid);
            return 0;
        }
    return pgdir;
}

// Allocate one page table for the machine for the kernel address
// space for scheduler processes.
void kvmalloc(void)
{
    kpgdir = setupkvm();
    switchkvm();
}

// Switch h/w page table register to the kernel-only page table,
// for when no process is running.
void switchkvm(void)
{
    lcr3(V2P(kpgdir)); // switch to the kernel page table
}

// Switch TSS and h/w page table to correspond to process p.
void switchuvm(struct proc* p)
{
    if(p == 0)
        panic("switchuvm: no process");
    if(p->kstack == 0)
        panic("switchuvm: no kstack");
    if(p->pgdir == 0)
        panic("switchuvm: no pgdir");

    pushcli();
    mycpu()->gdt[SEG_TSS]   = SEG16(STS_T32A, &mycpu()->ts, sizeof(mycpu()->ts) - 1, 0);
    mycpu()->gdt[SEG_TSS].s = 0;
    mycpu()->ts.ss0         = SEG_KDATA << 3;
    mycpu()->ts.esp0        = (uint)p->kstack + KSTACKSIZE;
    // setting IOPL=0 in eflags *and* iomb beyond the tss segment limit
    // forbids I/O instructions (e.g., inb and outb) from user space
    mycpu()->ts.iomb = (ushort)0xFFFF;
    ltr(SEG_TSS << 3);
    lcr3(V2P(p->pgdir)); // switch to process's address space
    popcli();
}

// Load the initcode into address 0 of pgdir.
// sz must be less than a page.
// see userinit() in proc.c
void inituvm(struct proc* proc, char* init, uint sz)
{
    char* mem;

    if(sz >= PGSIZE)
        panic("inituvm: more than a page");
    mem = kalloc();
    memset(mem, 0, PGSIZE);
    mappages(proc->pgdir, 0, PGSIZE, V2P(mem), PTE_W | PTE_U);
    // add mapping mem_phys -> (va(=0), pid of init)
    iptadd(proc, 0, V2P(mem));
    memmove(mem, init, sz);
}

// Load a program segment into pgdir.  addr must be page-aligned
// and the pages from addr to addr+sz must already be mapped.
int loaduvm(pde_t* pgdir, char* addr, struct inode* ip, uint offset, uint sz)
{
    uint i, pa, n;
    pte_t* pte;

    if((uint)addr % PGSIZE != 0)
        panic("loaduvm: addr must be page aligned");
    for(i = 0; i < sz; i += PGSIZE)
    {
        if((pte = walkpgdir(pgdir, addr + i, false)) == NULL)
            panic("loaduvm: address should exist");
        pa = PTE_ADDR(*pte);
        if(sz - i < PGSIZE)
            n = sz - i;
        else
            n = PGSIZE;
        if(readi(ip, P2V(pa), offset + i, n) != n)
            return -1;
    }
    return 0;
}

// Allocate page tables and physical memory to grow process from oldsz to
// newsz, which need not be page aligned.  Returns new size or 0 on error.
int allocuvm(pde_t* pgdir, uint oldsz, uint newsz)
{
    char* mem;
    uint a;

    if(newsz >= KERNBASE)
        return 0;
    if(newsz < oldsz)
        return oldsz;

    a = PGROUNDUP(oldsz);
    for(; a < newsz; a += PGSIZE)
    {
        mem = kalloc();
        if(mem == 0)
        {
            cprintf("allocuvm out of memory\n");
            deallocuvm(pgdir, newsz, oldsz, myproc()->pid);
            return 0;
        }
        memset(mem, 0, PGSIZE);
        if(mappages(pgdir, (char*)a, PGSIZE, V2P(mem), PTE_W | PTE_U) < 0)
        {
            cprintf("allocuvm out of memory (2)\n");
            deallocuvm(pgdir, newsz, oldsz, myproc()->pid);
            kfree(mem);
            return 0;
        }
        if(myproc() != NULL) // pgdir == myproc()->pgdir
        {
            // add mapping mem_phys -> (a, myproc()->pid)
            iptadd(myproc(), a, V2P(mem));
            // invalidate software-based TLB entry (pid, vpn)
            tlbinvalidate(myproc()->pid, VPN(a));
        }
    }
    return newsz;
}

// Deallocate user pages to bring the process size from oldsz to
// newsz.  oldsz and newsz need not be page-aligned, nor does newsz
// need to be less than oldsz.  oldsz can be larger than the actual
// process size.  Returns the new process size.
int deallocuvm(pde_t* pgdir, uint oldsz, uint newsz, int pid)
{
    pte_t* pte;
    uint a, pa;

    if(newsz >= oldsz)
    {
        return oldsz;
    }

    a = PGROUNDUP(newsz);
    for(; a < oldsz; a += PGSIZE)
    {
        pte = walkpgdir(pgdir, (char*)a, false);
        if(pte == NULL)
        {
            a = PGADDR(PDX(a) + 1, 0, 0) - PGSIZE;
        }
        else if((*pte & PTE_P) != 0)
        {
            pa = PTE_ADDR(*pte);
            if(pa == 0)
            {
                panic("kfree");
            }

            if((*pte & PTE_U) != 0) // we check user mode pages only
            {
                acquire(&iptable.lock);

                struct ipte* ipte = iptpop(pid, a, pa);
                if(ipte == NULL)
                {
                    panic("invalid iptable entry");
                }
                // add to free list
                ipte->next   = iptable.free;
                iptable.free = ipte;

                // do not free unless refcnt=0
                if(iptable.entries[PFN(pa)] == NULL)
                {
                    kfree(P2V(pa));
                }

                release(&iptable.lock);
            }
            else
            {
                kfree(P2V(pa));
            }
            *pte = 0;
            // invalidate TLB entry (pid, VPN(a))
            tlbinvalidate(pid, VPN(a));
        }
    }
    return newsz;
}

// Free a page table and all the physical memory pages
// in the user part.
void freevm(pde_t* pgdir, int pid)
{
    uint i;

    if(pgdir == 0)
        panic("freevm: no pgdir");
    deallocuvm(pgdir, KERNBASE, 0, pid);
    for(i = 0; i < NPDENTRIES; i++)
    {
        if((pgdir[i] & PTE_P) != 0)
        {
            char* v = P2V(PTE_ADDR(pgdir[i]));
            kfree(v);
        }
    }
    kfree((char*)pgdir);
}

// Given a parent process's page table, create a copy
// of it for a child.
pde_t* copyuvm(struct proc* parent, struct proc* child, uint sz)
{
    pde_t* d;
    pte_t* pte;
    uint pa, i;

    if((d = setupkvm()) == 0)
        return 0;
    for(i = 0; i < sz; i += PGSIZE)
    {
        if((pte = walkpgdir(parent->pgdir, (void*)i, false)) == NULL)
        {
            panic("copyuvm: pte should exist");
        }
        if((*pte & PTE_P) == 0)
        {
            panic("copyuvm: page not present");
        }

        pa = PTE_ADDR(*pte);
        if((*pte & PTE_U) == 0 ||              // supervisor mode pages
           (parent->policies & PRPO_COW) == 0) // parent disabled CoW
        {
            // Full Copy
            char* mem = kalloc();
            if(mem == NULL)
            {
                goto bad;
            }
            memmove(mem, (char*)P2V(pa), PGSIZE);

            pa = V2P(mem);
            if(mappages(d, (void*)i, PGSIZE, pa, PTE_FLAGS(*pte)) < 0)
            {
                kfree(mem);
                goto bad;
            }
        }
        else
        {
            // Copy-on-Write
            // parent pte
            *pte       = (*pte & ~PTE_W) | PTE_COW;
            uint flags = PTE_FLAGS(*pte);
            // create child pte
            if(mappages(d, (void*)i, PGSIZE, pa, flags) < 0)
            {
                goto bad;
            }
            // invalidate TLB entry for address i to ensure that the permission change is applied
            invlpg(i);
            // invalidate software-based TLB entry
            tlbinvalidate(parent->pid, VPN(i));
        }

        if((*pte & PTE_U) != 0) // add new ipt entry if user page
        {
            // add pa -> (address i, child->pid) mapping to inverted page table
            iptadd(child, i, pa);
        }
    }
    return d;

bad:
    freevm(d, child->pid);
    return 0;
}

// PAGEBREAK!

// Copy len bytes from p to user address va in page table pgdir.
// Most useful when pgdir is not the current page table.
// sw_vtop() ensures this only works for PTE_U pages.
int copyout(struct proc* proc, uint va, void* p, uint len)
{
    char* buf;
    uint n;

    buf = (char*)p;
    while(len > 0)
    {
        uint pa;
        uint flags;
        if(sw_vtop(proc, va, &pa, &flags) < 0) // lookup page table
        {
            return -1;
        }
        if((flags & PTE_COW) != 0) // destination is copy-on-write
        {
            // ignore for now because it is hard to handle
            panic("not implemented");
        }

        n = PGSIZE - VA_OFFSET(va);
        if(n > len)
            n = len;

        memmove((char*)P2V(pa), buf, n);
        len -= n;
        buf += n;
        va = (uint)PGROUNDDOWN(va) + PGSIZE;
    }
    return 0;
}

// === API for exec() ===
// these apis bypass software-based TLB

// Clear PTE_U on a page. Used to create an inaccessible
// page beneath the user stack.
void clearpteu(pde_t* pgdir, char* uva)
{
    pte_t* pte;

    pte = walkpgdir(pgdir, uva, false);
    if(pte == 0)
        panic("clearpteu");
    *pte &= ~PTE_U;
}

// copyout bypassing software-based TLB
// used by exec()
int copyoutpgdir(pde_t* pgdir, uint va, void* p, uint len)
{
    char* buf;
    uint n, va0;

    buf = (char*)p;
    while(len > 0)
    {
        va0 = (uint)PGROUNDDOWN(va);

        pte_t* pte = walkpgdir(pgdir, (void*)va0, false);
        if(pte == NULL)
        {
            return -1;
        }
        if((*pte & PTE_P) == 0)
        {
            return -1;
        }
        if((*pte & PTE_U) == 0)
        {
            return -1;
        }
        if((*pte & PTE_COW) != 0) // destination is copy-on-write
        {
            // ignore for now because it is hard to handle
            panic("not implemented");
        }

        n = PGSIZE - (va - va0);
        if(n > len)
            n = len;

        memmove((char*)P2V(PTE_ADDR(*pte)) + (va - va0), buf, n);
        len -= n;
        buf += n;
        va = va0 + PGSIZE;
    }
    return 0;
}

// PAGEBREAK!
//  Blank page.
// PAGEBREAK!
//  Blank page.
// PAGEBREAK!
//  Blank page.
