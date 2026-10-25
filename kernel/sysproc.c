#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"
#include "vm.h"
#include "sysinfo.h"

uint64
sys_exit(void)
{
  int n;
  argint(0, &n);
  kexit(n);
  return 0; // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return kfork();
}

uint64
sys_wait(void)
{
  uint64 p;
  argaddr(0, &p);
  return kwait(p);
}

uint64
sys_sbrk(void)
{
  uint64 addr;
  int t;
  int n;

  argint(0, &n);
  argint(1, &t);
  addr = myproc()->sz;

  if (t == SBRK_EAGER || n < 0) {
    if (growproc(n) < 0) {
      return -1;
    }
  } else {
    // Lazily allocate memory for this process: increase its memory
    // size but don't allocate memory. If the processes uses the
    // memory, vmfault() will allocate it.
    if (addr + n < addr)
      return -1;
    if (addr + n > TRAPFRAME)
      return -1;
    myproc()->sz += n;
  }
  return addr;
}

uint64
sys_pause(void)
{
  int n;
  uint ticks0;

  argint(0, &n);
  if (n < 0)
    n = 0;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (killed(myproc())) {
      release(&tickslock);
      return -1;
    }
    sleep_prepare(&ticks);
    release(&tickslock);
    sleep();
    acquire(&tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  argint(0, &pid);
  return kkill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

uint64
sys_trace(void)
{
  int mask;
  argint(0, &mask);
  myproc()->mask = mask;
  return 0;
}

uint64
sys_sysinfo(void)
{
  uint64 st; // User space buffer address for struct sysinfo*
  static struct sysinfo info;

  // Retrieve the 0th argument (user memory buffer pointer)
  argaddr(0, &st);

  // Gather system metrics into local kernel buffer
  filesinfo(&info);
  procsinfo(&info);

  struct proc *p = myproc();

  // Safely copy collected metrics from kernel space to user space
  if (copyout(p->pagetable, p->sz, st, (char *)&info, sizeof(info)) < 0) {
    return -1;
  }

  return 0;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;
  struct proc *p = myproc();

  // Retrieve the number of ticks to sleep from the first argument
  argint(0, &n);
  if (n < 0)
    n = 0;

  acquire(&tickslock);
  ticks0 = ticks;

  // Loop until the specified number of ticks have passed
  while (ticks - ticks0 < n) {
    if (p->killed) {
      release(&tickslock);
      return -1;
    }

    // Set the sleep channel to the system ticks variable p->chan != 0
    p->chan = &ticks;

    // Release the tickslock before calling sleep to avoid deadlocks
    release(&tickslock);

    sleep();

    // Reacquire the tickslock after waking up to check the condition again
    acquire(&tickslock);
  }

  release(&tickslock);
  return 0;
}
