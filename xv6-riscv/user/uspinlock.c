// Mutual exclusion spin locks.

#include "kernel/types.h"
#include "user/uspinlock.h"
#include "user/user.h"

void
uinitlock(struct uspinlock *lk, char *name)
{
  lk->name = name;
  lk->locked = 0;
  lk->tid = -1;
}

void panic1(char *msg) {
  printf("%s", msg);
  for(;;);
}

// Acquire the lock.
// Loops (spins) until the lock is acquired.
void
uacquire(struct uspinlock *lk)
{
  if(uholding(lk))
    panic1("uacquire");

  while(__sync_lock_test_and_set(&lk->locked, 1) != 0)
    ;

  __sync_synchronize();
  lk->tid = get_tid();
}

// Release the lock.
void
urelease(struct uspinlock *lk)
{
  if(!uholding(lk))
    panic1("urelease");

  lk->tid = -1;
  __sync_synchronize();
  __sync_lock_release(&lk->locked);
}

int
uholding(struct uspinlock *lk)
{
  return lk->locked && lk->tid == get_tid();
}