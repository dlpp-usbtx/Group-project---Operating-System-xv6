#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "kernel/param.h"
#include "kernel/riscv.h"
#include "kernel/sysinfo.h"
#include "user/user.h"

// Values from kernel/file.h and kernel/proc.h
enum { PIPE = 1, INODE = 2, DEVICE = 3 };
enum { SLEEPING = 2, RUNNABLE = 3, RUNNING = 4, ZOMBIE = 5 };

#define NSLEEP 4

static struct sysinfo info;
static int failures, checks;

static void
check(int ok, char *name)
{
  checks++;
  if (!ok)
    failures++;
  printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
}

// Take a snapshot of the current system state and validate it
static void
snapshot(void)
{
  if (sysinfo(&info) < 0) {
    printf("FAIL: sysinfo could not collect a snapshot\n");
    exit(1);
  }
  if (info.num_open_files < 0 || info.num_open_files > NFILE ||
      info.num_active_procs < 0 || info.num_active_procs > NPROC) {
    printf("FAIL: invalid snapshot counts\n");
    exit(1);
  }
}

static void
freememtest(void)
{
  uint64 before, allocated, released;
  int pages = 4;
  char *buf;

  snapshot();
  before = info.freemem;
  check(before > 0 && before % PGSIZE == 0,
        "freemem starts positive and page-aligned");

  buf = sbrk(pages * PGSIZE);
  check(buf != SBRK_ERROR, "sbrk allocates memory for freemem test");
  if (buf == SBRK_ERROR)
    return;
  for (int i = 0; i < pages; i++)
    buf[i * PGSIZE] = (char)i;
  snapshot();
  allocated = info.freemem;
  check(before >= allocated && before - allocated >= (uint64)pages * PGSIZE,
        "freemem decreases after touching allocated pages");

  sbrk(-pages * PGSIZE);
  snapshot();
  released = info.freemem;
  check(released >= allocated && released + PGSIZE >= before,
        "freemem returns after releasing allocated pages");

  int pid = fork();
  if (pid == 0) {
    char *child = sbrk(2 * PGSIZE);
    if (child != SBRK_ERROR) {
      child[0] = 1;
      child[PGSIZE] = 2;
    }
    exit(child != SBRK_ERROR ? 0 : 1);
  }
  int status = -1;
  check(pid > 0 && wait(&status) == pid && status == 0,
        "child allocation is released after exit and wait");
  snapshot();
  check(info.freemem + 2 * PGSIZE >= before,
        "freemem returns near its pre-fork value");
}

// Return the proc_info for the given PID
static struct proc_info *
process(int pid)
{
  for (int i = 0; i < info.num_active_procs; i++)
    if (info.procs[i].pid == pid)
      return &info.procs[i];
  return 0;
}

// Test whether the given process has the given file descriptor open
static int
hasfd(struct proc_info *p, int fd)
{
  if (!p || p->num_open_files < 0 || p->num_open_files > NOFILE)
    return 0;
  for (int i = 0; i < p->num_open_files; i++)
    if (p->open_fds[i] == fd)
      return 1;
  return 0;
}

// Test whether the given open_file_info has the given PID in the ref_pids list
static int
haspid(struct open_file_info *f, int pid)
{
  if (f->ref_pid_count < 0 || f->ref_pid_count > NPROC)
    return 0;
  for (int i = 0; i < f->ref_pid_count; i++)
    if (f->ref_pids[i] == pid)
      return 1;
  return 0;
}

// Count the number of entries that match the type, readable, writable, ref count, and PID(s).
static int
files(int type, int readable, int writable, int ref, int pid, int other)
{
  int n = 0;
  for (int i = 0; i < info.num_open_files; i++) {
    struct open_file_info *f = &info.files[i];
    if (f->type == type && f->readable == readable && f->writable == writable &&
        (int)f->ref == ref && haspid(f, pid) && (!other || haspid(f, other)))
      n++;
  }
  return n;
}

// Wait for the given PID to reach the given state (max 100 ticks)
static int
awaitstate(int pid, int state)
{
  int start = uptime();
  while (uptime() - start < 100) {
    snapshot();
    struct proc_info *p = process(pid);
    if (p && p->state == state)
      return 1;
    pause(1);
  }
  return 0;
}

static void
filetests(void)
{
  snapshot();
  int base = info.num_open_files;
  int fd = open("README", O_RDONLY);
  check(fd >= 0, "open README");
  if (fd < 0)
    return;
  snapshot();
  check(info.num_open_files == base + 1 && hasfd(process(getpid()), fd),
        "open adds one entry and records fd");
  int fd2 = open("README", O_RDONLY);
  snapshot();
  check(fd2 >= 0 && info.num_open_files == base + 2 && files(INODE, 1, 0, 1, getpid(), 0) == 2,
        "two opens create two independent entries");
  if (fd2 >= 0)
    close(fd2);
  fd2 = dup(fd);
  snapshot();
  check(fd2 >= 0 && info.num_open_files == base + 1 && files(INODE, 1, 0, 2, getpid(), 0) == 1 && hasfd(process(getpid()), fd2),
        "dup shares entry and increments ref");
  if (fd2 >= 0)
    close(fd2);
  close(fd);
  snapshot();
  check(info.num_open_files == base && !hasfd(process(getpid()), fd),
        "close restores entry count and removes fd");

  int modes[] = {O_RDONLY, O_WRONLY, O_RDWR};
  for (int i = 0; i < 3; i++) {
    fd = open("sysinfo.tmp", O_CREATE | modes[i]);
    snapshot();
    check(fd >= 0 && files(INODE, i != 1, i != 0, 1, getpid(), 0) == 1,
          i == 0   ? "O_RDONLY flags"
          : i == 1 ? "O_WRONLY flags"
                   : "O_RDWR flags");
    if (fd >= 0)
      close(fd);
  }
  unlink("sysinfo.tmp");

  int ends[2];
  if (pipe(ends) < 0) {
    check(0, "create pipe");
    return;
  }
  snapshot();
  check(info.num_open_files == base + 2 && files(PIPE, 1, 0, 1, getpid(), 0) == 1 && files(PIPE, 0, 1, 1, getpid(), 0) == 1,
        "pipe creates separate read and write entries");
  close(ends[0]);
  close(ends[1]);

  snapshot();
  int initial = process(getpid())->num_open_files;
  int opened[NOFILE], n = 0;
  while (n < NOFILE && (fd = open("README", O_RDONLY)) >= 0)
    opened[n++] = fd;
  int extra = open("README", O_RDONLY);
  snapshot();
  check(n == NOFILE - initial && extra == -1 && process(getpid())->num_open_files == NOFILE, "NOFILE limit");
  if (extra >= 0)
    close(extra);
  while (n)
    close(opened[--n]);
  snapshot();
  check(info.num_open_files == base && process(getpid())->num_open_files == initial, "fd exhaustion cleanup");
}

// Test `fork` and `sysinfo` for the child process.
static void
forktest(void)
{
  int ready[2], gate[2];
  if (pipe(ready) < 0) {
    check(0, "fork ready pipe");
    return;
  }
  if (pipe(gate) < 0) {
    close(ready[0]);
    close(ready[1]);
    check(0, "fork gate pipe");
    return;
  }
  int fd = open("README", O_RDONLY);
  if (fd < 0) {
    close(ready[0]);
    close(ready[1]);
    close(gate[0]);
    close(gate[1]);
    check(0, "fork shared file");
    return;
  }
  int parent = getpid(), pid = fork();
  if (pid == 0) {
    close(ready[0]);
    close(gate[1]);

    int ok = sysinfo(&info) == 0;
    struct proc_info *p = ok ? process(getpid()) : 0;
    char result = p && p->parent_pid == parent && p->state == RUNNING && hasfd(p, fd);

    write(ready[1], &result, 1);
    close(ready[1]);

    char token;
    read(gate[0], &token, 1);
    close(gate[0]);
    close(fd);

    exit(result ? 0 : 1);
  }
  close(ready[1]);
  close(gate[0]);

  if (pid < 0) {
    check(0, "fork");
    close(ready[0]);
    close(gate[1]);
    close(fd);
    return;
  }
  char result = 0;
  check(read(ready[0], &result, 1) == 1 && result, "child sysinfo returns own PID, parent, RUNNING and inherited fd");
  close(ready[0]);

  check(awaitstate(pid, SLEEPING), "child blocked on pipe is SLEEPING");

  snapshot();
  check(files(INODE, 1, 0, 2, parent, pid) == 1, "fork shares file with ref=2 and both PIDs");
  // Closing the last writer releases the child without timing assumptions.
  close(gate[1]);

  check(awaitstate(pid, ZOMBIE), "exited child is ZOMBIE before wait");
  int status = -1;
  check(wait(&status) == pid && status == 0, "wait reaps successful child");
  snapshot();
  check(process(pid) == 0 && files(INODE, 1, 0, 1, parent, 0) == 1, "wait removes child and exit releases shared file reference");
  close(fd);
}

static void
dupchaintest(void)
{
  int fd = open("README", O_RDONLY);
  if (fd < 0) {
    check(0, "dup chain: open README");
    return;
  }
  int fd2 = dup(fd);
  int fd3 = fd2 >= 0 ? dup(fd2) : -1;
  snapshot();
  check(fd2 >= 0 && fd3 >= 0 && files(INODE, 1, 0, 3, getpid(), 0) == 1 && hasfd(process(getpid()), fd3),
        "two dups raise ref to 3 on a single entry");
  if (fd3 >= 0)
    close(fd3);
  if (fd2 >= 0)
    close(fd2);
  close(fd);
}

static void
pipeforktest(void)
{
  int p[2];
  if (pipe(p) < 0) {
    check(0, "pipe + fork: create pipe");
    return;
  }
  int parent = getpid(), pid = fork();
  if (pid < 0) {
    check(0, "pipe + fork: fork");
    close(p[0]);
    close(p[1]);
    return;
  }
  if (pid == 0) {
    // Child result goes back through the exit status (no extra pipe needed).
    snapshot();
    int ok = files(PIPE, 1, 0, 2, parent, getpid()) == 1 && files(PIPE, 0, 1, 2, parent, getpid()) == 1;
    close(p[0]);
    close(p[1]);
    exit(ok ? 0 : 1);
  }
  int status = -1;
  check(wait(&status) == pid && status == 0, "pipe + fork: both pipe ends have ref=2 and list both PIDs");
  snapshot();
  check(files(PIPE, 1, 0, 1, parent, 0) == 1 && files(PIPE, 0, 1, 1, parent, 0) == 1,
        "pipe + fork: refs drop back to 1 after child exits");
  close(p[0]);
  close(p[1]);
}

static void
sleepertest(void)
{
  int gate[2], pids[NSLEEP], n = 0, base, sleeping = 0, reaped = 0;
  if (pipe(gate) < 0) {
    check(0, "sleepers: create pipe");
    return;
  }
  snapshot();
  base = info.num_active_procs;
  for (int i = 0; i < NSLEEP; i++) {
    int pid = fork();
    if (pid < 0)
      break;
    if (pid == 0) {
      close(gate[1]);
      char c;
      read(gate[0], &c, 1);  // blocks until the writer end is closed
      exit(0);
    }
    pids[n++] = pid;
  }
  close(gate[0]);
  for (int i = 0; i < n; i++)
    awaitstate(pids[i], SLEEPING);
  snapshot();
  for (int i = 0; i < n; i++) {
    struct proc_info *q = process(pids[i]);
    if (q && q->state == SLEEPING)
      sleeping++;
  }
  check(n == NSLEEP && sleeping == NSLEEP, "four children are SLEEPING at the same time");
  check(info.num_active_procs == base + NSLEEP, "num_active_procs grows by the number of children");
  close(gate[1]);  // last writer closed: all readers get EOF

  for (int i = 0; i < n; i++)
    if (wait(0) > 0)
      reaped++;
  snapshot();
  check(reaped == NSLEEP && info.num_active_procs == base, "all sleepers reaped and process count back to base");
}

static void
runnabletest(void)
{
  // More CPU-bound children than the default three CPUs. Poll with a deadline.
  // Test that at least one child is RUNNABLE at some point during the test.
  int pids[8], n = 0, seen = 0;
  for (int i = 0; i < 8; i++) {
    int pid = fork();
    if (pid < 0)
      break;
    if (pid == 0) {
      for (;;) { 
        /* timer interrupts preempt this process */
      }
    }
    pids[n++] = pid;
  }
  
  int start = uptime();
  while (uptime() - start < 100) {
    snapshot();
    for (int i = 0; i < n; i++) {
      struct proc_info *p = process(pids[i]);
      if (p && p->state == RUNNABLE)
        seen = 1;
    }
    if (seen)
      break;
    pause(1);
  }
  check(n == 8 && seen, "multiple children expose RUNNABLE state");
  
  for (int i = 0; i < n; i++)
    kill(pids[i]);
  for (int i = 0; i < n; i++)
    wait(0);
}

int
main(void)
{
  printf("sysinfotest: run directly from the shell without redirection\n");
  
  snapshot();
  struct proc_info *p = process(getpid());
  check(p && hasfd(p, 0) && hasfd(p, 1) && hasfd(p, 2), "initial stdin/stdout/stderr descriptors");
  int devices = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == DEVICE && haspid(&info.files[i], getpid()))
      devices++;
  check(devices == 1, "initial console is one shared DEVICE entry");
  check(p && p->state == RUNNING, "calling process is RUNNING");
  
  filetests();
  freememtest();
  dupchaintest();
  forktest();
  pipeforktest();
  sleepertest();
  runnabletest();
  
  snapshot();
  p = process(getpid());
  int before = p ? p->sched_count : -1;
  for (int i = 0; i < 5; i++)
    pause(1);
  snapshot();
  p = process(getpid());
  check(before >= 0 && p && p->sched_count > before, "sched_count increases after repeated pause");
 
  // Run last: a broken implementation may corrupt the executable at address 0.
  check(sysinfo((struct sysinfo *)~(uint64)0) == -1, "invalid high pointer returns -1");
  check(sysinfo(0) == -1, "null pointer returns -1");
  snapshot();
  check(process(getpid()) != 0, "sysinfo still works after invalid pointers");
  printf("sysinfotest: %d/%d passed, %d failed\n", checks - failures, checks, failures);
  exit(failures ? 1 : 0);
}