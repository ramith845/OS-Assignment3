#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

void thread_init(struct proc *p) {
    for(int i = 0; i < MAXTHREADS; i++) {
        initlock(&p->thread[i].lock, "thread_lock");
        p->thread[i].state = UNUSED;
        p->thread[i].priority = 0;
        p->thread[i].tid = i;
    }

    p->active_threads = 1;
    p->last_scheduled_tid = -1;
}

extern void usertrap(void);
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
    uint64 user_sp = t->trapframe->sp;
    *(t->trapframe) = *(mythread()->trapframe);
    t->trapframe->sp = user_sp;
    
    t->trapframe->a0 = args[0];
    t->trapframe->a1 = args[1];
    t->trapframe->a2 = args[2];
    t->trapframe->a3 = args[3];
    t->trapframe->a4 = args[4];
    t->trapframe->a5 = args[5];

    t->trapframe->epc = entry_func;
    t->trapframe->kernel_satp = r_satp();         // kernel page table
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
    t->chan = 0;
    p->active_threads--;
    printf("thread_destroy: proc=%d tid=%d priority=%d active=%d\n",
           p->pid, t->tid, t->priority, p->active_threads);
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

    for(;;) {
        int best_tid = -1;
        int best_priority = 0;
        int alt_tid = -1;
        int alt_priority = 0;
        int last = p->last_scheduled_tid;

        for(int i = 0; i < MAXTHREADS; i++) {
            struct thread *t = &p->thread[i];
            acquire(&t->lock);

            if(t->state == RUNNABLE) {
                if(best_tid == -1 || t->priority > best_priority) {
                    best_tid = i;
                    best_priority = t->priority;
                }

                if(i != last && (alt_tid == -1 || t->priority > alt_priority)) {
                    alt_tid = i;
                    alt_priority = t->priority;
                }
            }

            release(&t->lock);
        }

        if(best_tid < 0)
            return;

        int chosen_tid;
        if(best_tid == last && alt_tid != -1)
            chosen_tid = alt_tid;
        else
            chosen_tid = best_tid;

        struct thread *chosen = &p->thread[chosen_tid];
        acquire(&chosen->lock);
        if(chosen->state != RUNNABLE) {
            release(&chosen->lock);
            continue;
        }

        chosen->state = RUNNING;
        c->proc = p;
        c->thread = chosen;
        c->tid = chosen->tid;
        p->last_scheduled_tid = chosen->tid;

        print_schedule(p, chosen->tid);

        swtch(&c->context, &chosen->context);

        c->proc = 0;
        c->thread = 0;
        c->tid = -1;

        release(&chosen->lock);
        return;
    }
}