#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

extern void usertrap(void);

void thread_init(struct proc *p) {
    for(int i = 0; i < MAXTHREADS; i++) {
        initlock(&p->thread[i].lock, "thread_lock");
        p->thread[i].state = UNUSED;
        p->thread[i].priority = 0;
        p->thread[i].tid = i;
    }

    p->active_threads = 1;
    p->last_thread_sch = -1;
}

void thread_create(uint64 entry_func, uint64 args[], int priority) { 
    // CSE 536: (Task 2.2.2) - Write the thread creation logic
    struct proc* p = myproc();
    int i;
    // find an UNUSED thread
    for (i = 0; i < MAXTHREADS; i++)
    {
        if(p->thread[i].state == UNUSED)
        {
            p->thread[i].state = USED;
            p->thread[i].tid = i;
            p->thread[i].priority = priority;
            break;
        }
    }

    if(i >= MAXTHREADS) {
        return;
    }

    // set correct user + kernel context
    struct thread *t = &p->thread[i];
    uint64 sp = t->trapframe->sp;
    *(t->trapframe) = *(mythread()->trapframe);

    t->trapframe->a0 = args[0];
    t->trapframe->a1 = args[1];
    t->trapframe->a2 = args[2];
    t->trapframe->a3 = args[3];
    t->trapframe->a4 = args[4];
    t->trapframe->a5 = args[5];
    t->trapframe->sp = sp;
    t->trapframe->epc = entry_func;
    t->trapframe->kernel_satp = r_satp();
    t->trapframe->kernel_sp = KSTACK(p->pid, i) + PGSIZE;
    t->trapframe->kernel_trap = (uint64)usertrap;
    t->trapframe->kernel_hartid = r_tp(); 
    
    memset(&t->context, 0, sizeof(t->context));
    t->context.ra = (uint64)forkret;
    t->context.sp = KSTACK(p->pid, i) + PGSIZE;
    t->state = RUNNABLE; 
    
    p->active_threads++;
}

void thread_destroy() {
    // CSE 536: (Task 2.2.2) - Reset thread state + yield to scheduler
    struct proc* p = myproc();
    struct thread* t = mythread();

    acquire(&t->lock);
    t->state = UNUSED;
    p->active_threads--;
    sched();
}

int get_active_threads() {
    // CSE 536: (Task 2.2.2) - Get the total no of RUNNABLE threads of this process
    return myproc()->active_threads;
}

int get_tid() {
    // CSE 536: (Task 2.2.2) - Get TID of current thread
    return mythread()->tid;
}


// CSE 536: (Task 2.2.3) - Implement the scheduling algorithms
void roundRobin(struct proc *p) {
    struct cpu *c = mycpu();
    struct thread *t;
    
    for(t = p->thread; t < &p->thread[MAXTHREADS]; t++) 
    {
        acquire(&t->lock);
        if(t->state == RUNNABLE) {
            t->state = RUNNING;
            c->proc = p;
            c->thread = t;
            c->tid = t->tid;

            print_schedule(p, t->tid);
            
            swtch(&c->context, &t->context);
            
            c->proc = 0;
            c->thread = 0;
            c->tid = -1;
        }
        release(&t->lock);
    }
}

void priorityScheduling(struct proc *p)
{
    struct cpu *c = mycpu();

    while(1) 
    {
        int top_tid = -1;
        int top_priority = 0;
        int alt_tid = -1;
        int alt_priority = 0;
        int last_thread_sch = p->last_thread_sch;

        for(int i = 0; i < MAXTHREADS; i++) {
            struct thread *t = &p->thread[i];
            acquire(&t->lock);

            if(t->state == RUNNABLE) {
                if(top_tid == -1 || t->priority > top_priority) {
                    top_tid = i;
                    top_priority = t->priority;
                }

                if(i != last_thread_sch && (alt_tid == -1 || t->priority > alt_priority)) {
                    alt_tid = i;
                    alt_priority = t->priority;
                }
            }

            release(&t->lock);
        }

        if(top_tid < 0)
            return;

        int selected = (top_tid == last_thread_sch && alt_tid != -1) ? alt_tid : top_tid;
        struct thread *t = &p->thread[selected];

        acquire(&t->lock);
        if(t->state != RUNNABLE) {
            release(&t->lock);
            continue;
        }

        p->last_thread_sch = t->tid;
        
        t->state = RUNNING;
        c->proc = p;
        c->thread = t;
        c->tid = t->tid;

        print_schedule(p, t->tid);

        swtch(&c->context, &t->context);

        c->proc = 0;
        c->thread = 0;
        c->tid = -1;

        release(&t->lock);
        return;
    }
}