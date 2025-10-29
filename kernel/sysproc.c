#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

extern uint now_ticks(void);

uint64 sys_exit(void) {
  int n;
  if (argint(0, &n) < 0) return -1;
  exit(n);
  return 0;  // not reached
}

uint64 sys_getpid(void) { return myproc()->pid; }

uint64 sys_fork(void) { return fork(); }

uint64 sys_wait(void) {
  uint64 p;
  if (argaddr(0, &p) < 0) return -1;
  return wait(p);
}

uint64 sys_sbrk(void) {
  int addr;
  int n;

  if (argint(0, &n) < 0) return -1;
  addr = myproc()->sz;
  if (growproc(n) < 0) return -1;
  return addr;
}

uint64 sys_sleep(void) {
  int n;
  uint ticks0;

  if (argint(0, &n) < 0) return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while (ticks - ticks0 < n) {
    if (myproc()->killed) {
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64 sys_kill(void) {
  int pid;

  if (argint(0, &pid) < 0) return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64 sys_uptime(void) {
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

uint64 sys_rename(void) {
  char name[16];
  int len = argstr(0, name, MAXPATH);
  if (len < 0) {
    return -1;
  }
  struct proc *p = myproc();
  memmove(p->name, name, len);
  p->name[len] = '\0';
  return 0;
}

uint64 sys_pstate(void)
{
  int pid;
  uint64 u_running, u_runnable, u_sleep;

  if(argint(0, &pid) < 0) return -1;
  if(argaddr(1, &u_running) < 0) return -1;
  if(argaddr(2, &u_runnable) < 0) return -1;
  if(argaddr(3, &u_sleep) < 0) return -1;

  struct proc *p;
  int found = 0;

  for(p = proc; p < &proc[NPROC]; p++){
    acquire(&p->lock);
    if(p->pid == pid){
      uint t = now_ticks();
      uint delta = (p->last_tick && t >= p->last_tick) ? (t - p->last_tick) : 0;

      uint run = p->ticks_running;
      uint runa = p->ticks_runnable;
      uint slp = p->ticks_sleeping;
      switch(p->last_state_snapshot){
        case RUNNING:  run  += delta; break;
        case RUNNABLE: runa += delta; break;
        case SLEEPING: slp  += delta; break;
        default: break;
      }
      release(&p->lock);

      if(copyout(myproc()->pagetable, u_running, (char*)&run,  sizeof(uint))<0) return -1;
      if(copyout(myproc()->pagetable, u_runnable,(char*)&runa, sizeof(uint))<0) return -1;
      if(copyout(myproc()->pagetable, u_sleep,   (char*)&slp,  sizeof(uint))<0) return -1;

      found = 1;
      break;
    } else {
      release(&p->lock);
    }
  }
  return found ? 0 : -1;
}

uint64
sys_cpustate(void)
{
  uint64 u_arr;
  if(argaddr(0, &u_arr) < 0) return -1;

  uint tmp[NCPU];
  for(int i=0;i<NCPU;i++){
    struct cpu *c = &cpus[i];
    tmp[i] = c->user_ticks;
  }
  // 拷贝到用户数组
  if(copyout(myproc()->pagetable, u_arr, (char*)tmp, sizeof(tmp)) < 0)
    return -1;
  return 0;
}

uint64 sys_setnice(void)
{
  int n;
  if (argint(0, &n) < 0) return -1;
  if (n < 1 || n > 3) return -1;

  struct proc *p = myproc();
  acquire(&p->lock);
  p->nice = n;

  release(&p->lock);
  return 0;
}


