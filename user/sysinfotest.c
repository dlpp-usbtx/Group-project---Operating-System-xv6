#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "kernel/sysinfo.h"
#include "user/user.h"

// ============================================================
//  Constants matching kernel enums (copied to avoid includes)
//  file type: FD_NONE=0, FD_PIPE=1, FD_INODE=2, FD_DEVICE=3
//  proc state: UNUSED=0,USED=1,SLEEPING=2,RUNNABLE=3,RUNNING=4,ZOMBIE=5
// ============================================================
#define FD_NONE   0
#define FD_PIPE   1
#define FD_INODE  2
#define FD_DEVICE 3

#define ST_UNUSED   0
#define ST_USED     1
#define ST_SLEEPING 2
#define ST_RUNNABLE 3
#define ST_RUNNING  4
#define ST_ZOMBIE   5

static struct sysinfo info;

// ============================================================
//  Helper: check sysinfo() succeeds
// ============================================================
static void
must_sysinfo(void)
{
  if (sysinfo(&info) < 0) {
    printf("  [FAIL] sysinfo() returned error\n");
    exit(1);
  }
}

// ============================================================
//  Helper: find a file entry in info by pid and fd
//  Returns index into info.files[], or -1.
// ============================================================
static int __attribute__((unused))
find_file_by_ref(int expected_ref)
{
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].ref == expected_ref)
      return i;
  return -1;
}

// ============================================================
//  Helper: find proc_info entry by pid
// ============================================================
static int
find_proc(int pid)
{
  for (int i = 0; i < info.num_active_procs; i++)
    if (info.procs[i].pid == pid)
      return i;
  return -1;
}

// ============================================================
//  Helper: check whether pid appears in file entry's ref_pids
// ============================================================
static int
pid_in_file_refs(int fi, int pid)
{
  for (int j = 0; j < info.files[fi].ref_pid_count; j++)
    if (info.files[fi].ref_pids[j] == pid)
      return 1;
  return 0;
}

// ============================================================
//  Helper: print full sysinfo snapshot (compact)
// ============================================================
static void
print_sysinfo(void)
{
  printf("  Open files (%d):\n", info.num_open_files);
  for (int i = 0; i < info.num_open_files; i++) {
    printf("    [%d] type=%d r=%d w=%d ref=%d pids(", i, info.files[i].type,
           info.files[i].readable, info.files[i].writable, info.files[i].ref);
    for (int j = 0; j < info.files[i].ref_pid_count; j++)
      printf("%d%s", info.files[i].ref_pids[j],
             j + 1 < info.files[i].ref_pid_count ? "," : "");
    printf(")\n");
  }

  printf("  Active procs (%d):\n", info.num_active_procs);
  for (int i = 0; i < info.num_active_procs; i++) {
    printf("    pid=%d ppid=%d state=%d sched=%d fds(", info.procs[i].pid,
           info.procs[i].parent_pid, info.procs[i].state,
           info.procs[i].sched_count);
    for (int k = 0; k < info.procs[i].num_open_files; k++)
      printf("%d%s", info.procs[i].open_fds[k],
             k + 1 < info.procs[i].num_open_files ? "," : "");
    printf(")\n");
  }
}

// ============================================================
//  CASE 1: Baseline — stdin/stdout/stderr are DEVICE type
// ============================================================
static void
test_baseline(void)
{
  printf("\n[Case 1] Baseline: stdin/stdout/stderr should be DEVICE\n");
  must_sysinfo();
  print_sysinfo();

  int found_device = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == FD_DEVICE)
      found_device++;

  if (found_device >= 3)
    printf("  [PASS] At least 3 DEVICE-type files found\n");
  else
    printf("  [FAIL] Expected >=3 DEVICE files, got %d\n", found_device);
}

// ============================================================
//  CASE 2: open() increases count, close() decreases it
// ============================================================
static void
test_open_close(void)
{
  printf("\n[Case 2] open() increases file count; close() decreases it\n");
  must_sysinfo();
  int before = info.num_open_files;

  int fd = open("README", O_RDONLY);
  if (fd < 0) {
    printf("  [SKIP] README not found\n");
    return;
  }

  must_sysinfo();
  int after_open = info.num_open_files;

  close(fd);
  must_sysinfo();
  int after_close = info.num_open_files;

  printf("  before=%d  after_open=%d  after_close=%d\n", before, after_open,
         after_close);

  if (after_open == before + 1)
    printf("  [PASS] open() increased count by 1\n");
  else
    printf("  [FAIL] Expected %d, got %d after open\n", before + 1, after_open);

  if (after_close == before)
    printf("  [PASS] close() restored count\n");
  else
    printf("  [FAIL] Expected %d, got %d after close\n", before, after_close);
}

// ============================================================
//  CASE 3: Open same file twice → 2 entries (different ftable slots)
//           dup()             → still 1 entry, ref increases
// ============================================================
static void
test_open_twice_vs_dup(void)
{
  printf("\n[Case 3] Open same file twice vs dup()\n");

  // --- 3a: Open twice ---
  int fd1 = open("README", O_RDONLY);
  int fd2 = open("README", O_RDONLY);
  if (fd1 < 0 || fd2 < 0) {
    printf("  [SKIP] Cannot open README twice\n");
    if (fd1 >= 0)
      close(fd1);
    if (fd2 >= 0)
      close(fd2);
    return;
  }
  must_sysinfo();
  int mypid = getpid();
  // Count inode entries that this proc holds (ref==1 each)
  int inode_entries_ref1 = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == FD_INODE && info.files[i].ref == 1 &&
        pid_in_file_refs(i, mypid))
      inode_entries_ref1++;

  printf("  After open x2: INODE entries with ref=1 held by this proc = %d\n",
         inode_entries_ref1);
  if (inode_entries_ref1 >= 2)
    printf("  [PASS] Two separate ftable entries created\n");
  else
    printf("  [FAIL] Expected >=2 separate entries\n");

  close(fd1);
  close(fd2);

  // --- 3b: dup ---
  int fd3 = open("README", O_RDONLY);
  if (fd3 < 0) {
    printf("  [SKIP] Cannot open README for dup test\n");
    return;
  }
  int fd4 = dup(fd3);
  if (fd4 < 0) {
    printf("  [SKIP] dup() failed\n");
    close(fd3);
    return;
  }

  must_sysinfo();
  // Find a file entry with ref == 2 owned by this proc
  int found_ref2 = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == FD_INODE && info.files[i].ref == 2 &&
        pid_in_file_refs(i, mypid))
      found_ref2 = 1;

  if (found_ref2)
    printf("  [PASS] dup(): single ftable entry with ref=2\n");
  else
    printf("  [FAIL] Could not find ftable entry with ref=2 after dup\n");

  close(fd3);
  close(fd4);
}

// ============================================================
//  CASE 4: fork() — child shares file, ref=2, both PIDs listed
// ============================================================
static void
test_fork_sharing(void)
{
  printf("\n[Case 4] fork() shares open file: ref=2, both PIDs in ref_pids\n");

  int fd = open("README", O_RDONLY);
  if (fd < 0) {
    printf("  [SKIP] Cannot open README\n");
    return;
  }

  int parent_pid = getpid();
  int pid = fork();
  if (pid < 0) {
    printf("  [FAIL] fork() failed\n");
    close(fd);
    return;
  }

  if (pid == 0) {
    // Child: call sysinfo and print, then exit
    must_sysinfo();
    printf("  [Child pid=%d] Snapshot:\n", getpid());
    print_sysinfo();

    // Verify ref=2 and both PIDs present
    int ok_ref = 0, ok_pids = 0;
    for (int i = 0; i < info.num_open_files; i++) {
      if (info.files[i].type == FD_INODE && info.files[i].ref == 2) {
        ok_ref = 1;
        int has_parent = pid_in_file_refs(i, parent_pid);
        int has_child = pid_in_file_refs(i, getpid());
        if (has_parent && has_child)
          ok_pids = 1;
      }
    }
    if (ok_ref)
      printf("  [PASS] ref=2 found\n");
    else
      printf("  [FAIL] ref=2 not found\n");
    if (ok_pids)
      printf("  [PASS] both PIDs in ref_pids\n");
    else
      printf("  [FAIL] both PIDs not found in ref_pids\n");

    close(fd);
    exit(0);
  } else {
    wait(0);
    close(fd);
    printf("  [INFO] Parent done waiting\n");
  }
}

// ============================================================
//  CASE 5: pipe() creates 2 entries of type PIPE
// ============================================================
static void
test_pipe(void)
{
  printf("\n[Case 5] pipe() creates 2 PIPE-type entries\n");
  must_sysinfo();
  int before_pipe = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == FD_PIPE)
      before_pipe++;

  int pfd[2];
  if (pipe(pfd) < 0) {
    printf("  [FAIL] pipe() failed\n");
    return;
  }

  must_sysinfo();
  int after_pipe = 0;
  for (int i = 0; i < info.num_open_files; i++)
    if (info.files[i].type == FD_PIPE)
      after_pipe++;

  printf("  PIPE entries before=%d after=%d\n", before_pipe, after_pipe);
  if (after_pipe == before_pipe + 2)
    printf("  [PASS] 2 PIPE entries created\n");
  else
    printf("  [FAIL] Expected %d PIPE entries, got %d\n", before_pipe + 2,
           after_pipe);

  close(pfd[0]);
  close(pfd[1]);
}

// ============================================================
//  CASE 6: O_RDONLY, O_WRONLY, O_RDWR — check readable/writable
// ============================================================
static void
test_open_modes(void)
{
  printf("\n[Case 6] Open modes: O_RDONLY / O_WRONLY / O_RDWR\n");

  // Create a temp file first
  int cfd = open("tmpmode", O_CREATE | O_RDWR);
  if (cfd < 0) {
    printf("  [SKIP] Cannot create tmpmode\n");
    return;
  }
  close(cfd);

  int mypid = getpid();

  // O_RDONLY
  int fd_r = open("tmpmode", O_RDONLY);
  must_sysinfo();
  for (int i = 0; i < info.num_open_files; i++) {
    if (info.files[i].type == FD_INODE && pid_in_file_refs(i, mypid) &&
        info.files[i].readable == 1 && info.files[i].writable == 0) {
      printf("  [PASS] O_RDONLY: readable=1, writable=0\n");
      break;
    }
  }
  close(fd_r);

  // O_WRONLY
  int fd_w = open("tmpmode", O_WRONLY);
  must_sysinfo();
  for (int i = 0; i < info.num_open_files; i++) {
    if (info.files[i].type == FD_INODE && pid_in_file_refs(i, mypid) &&
        info.files[i].readable == 0 && info.files[i].writable == 1) {
      printf("  [PASS] O_WRONLY: readable=0, writable=1\n");
      break;
    }
  }
  close(fd_w);

  // O_RDWR
  int fd_rw = open("tmpmode", O_RDWR);
  must_sysinfo();
  for (int i = 0; i < info.num_open_files; i++) {
    if (info.files[i].type == FD_INODE && pid_in_file_refs(i, mypid) &&
        info.files[i].readable == 1 && info.files[i].writable == 1) {
      printf("  [PASS] O_RDWR:   readable=1, writable=1\n");
      break;
    }
  }
  close(fd_rw);
  unlink("tmpmode");
}

// ============================================================
//  CASE 7: Exhaust file descriptors (open until NOFILE)
// ============================================================
static void
test_exhaust_fd(void)
{
  printf("\n[Case 7] Exhaust fds: open until NOFILE limit\n");

  int fds[NOFILE];
  int count = 0;

  // fd 0,1,2 already open — open NOFILE-3 more
  for (int i = 0; i < NOFILE; i++) {
    fds[i] = open("README", O_RDONLY);
    if (fds[i] < 0)
      break;
    count++;
  }
  printf("  Opened %d extra fds (expect ~%d)\n", count, NOFILE - 3);

  must_sysinfo();
  int mypid = getpid();
  int pi = find_proc(mypid);
  if (pi >= 0)
    printf("  This proc has %d open fds in sysinfo\n",
           info.procs[pi].num_open_files);

  // Next open should fail
  int fd_fail = open("README", O_RDONLY);
  if (fd_fail < 0)
    printf("  [PASS] open() correctly failed when fds exhausted\n");
  else {
    printf("  [FAIL] open() succeeded unexpectedly (fd=%d)\n", fd_fail);
    close(fd_fail);
  }

  for (int i = 0; i < count; i++)
    close(fds[i]);
}

// ============================================================
//  CASE 8: Multiple child processes — observe various states
// ============================================================
static void
test_multiple_procs(void)
{
  printf("\n[Case 8] Multiple children — observe proc states\n");

#define N_CHILDREN 4
  int pids[N_CHILDREN];
  int pp[N_CHILDREN][2]; // pipes to sync children

  // Spawn N children, each blocks reading a pipe
  for (int i = 0; i < N_CHILDREN; i++) {
    if (pipe(pp[i]) < 0) {
      printf("  [FAIL] pipe\n");
      return;
    }
    pids[i] = fork();
    if (pids[i] < 0) {
      printf("  [FAIL] fork\n");
      return;
    }
    if (pids[i] == 0) {
      // child: block on pipe read (SLEEPING)
      close(pp[i][1]);
      char buf[1];
      read(pp[i][0], buf, 1);
      close(pp[i][0]);
      exit(0);
    }
    close(pp[i][0]); // parent closes read end
  }

  // Give children time to block
  sleep(5);

  must_sysinfo();
  printf("  Snapshot with %d sleeping children:\n", N_CHILDREN);
  print_sysinfo();

  int sleeping = 0;
  for (int i = 0; i < info.num_active_procs; i++)
    if (info.procs[i].state == ST_SLEEPING)
      sleeping++;

  printf("  SLEEPING procs in snapshot: %d\n", sleeping);
  if (sleeping >= N_CHILDREN)
    printf("  [PASS] All %d children are SLEEPING\n", N_CHILDREN);
  else
    printf("  [INFO] sleeping=%d (may include other procs)\n", sleeping);

  // Wake children
  for (int i = 0; i < N_CHILDREN; i++) {
    write(pp[i][1], "x", 1);
    close(pp[i][1]);
  }
  for (int i = 0; i < N_CHILDREN; i++)
    wait(0);
#undef N_CHILDREN
}

// ============================================================
//  CASE 9: ZOMBIE state — child exits before parent wait()
// ============================================================
static void
test_zombie(void)
{
  printf("\n[Case 9] ZOMBIE: child exits, parent has not called wait()\n");

  int pid = fork();
  if (pid < 0) {
    printf("  [FAIL] fork\n");
    return;
  }
  if (pid == 0) {
    exit(0); // child exits immediately
  }

  // Parent: give child time to become zombie, then check
  sleep(5);
  must_sysinfo();

  int zi = find_proc(pid);
  if (zi >= 0 && info.procs[zi].state == ST_ZOMBIE)
    printf("  [PASS] Child PID %d is ZOMBIE before wait()\n", pid);
  else if (zi >= 0)
    printf("  [INFO] Child PID %d state=%d (not ZOMBIE=%d)\n", pid,
           info.procs[zi].state, ST_ZOMBIE);
  else
    printf("  [INFO] Child PID %d not found (already reaped?)\n", pid);

  wait(0); // reap

  must_sysinfo();
  int zi2 = find_proc(pid);
  if (zi2 < 0)
    printf("  [PASS] Child PID %d disappeared after wait()\n", pid);
  else
    printf("  [FAIL] Child PID %d still in proc table after wait()\n", pid);
}

// ============================================================
//  CASE 10: sched_count increases after sleep/yield
// ============================================================
static void
test_sched_count(void)
{
  printf("\n[Case 10] sched_count increases over time\n");
  int mypid = getpid();

  must_sysinfo();
  int pi = find_proc(mypid);
  int sched_before = (pi >= 0) ? info.procs[pi].sched_count : -1;
  printf("  sched_count before sleep: %d\n", sched_before);

  // sleep forces rescheduling
  sleep(10);

  must_sysinfo();
  pi = find_proc(mypid);
  int sched_after = (pi >= 0) ? info.procs[pi].sched_count : -1;
  printf("  sched_count after sleep:  %d\n", sched_after);

  if (sched_after > sched_before)
    printf("  [PASS] sched_count increased (%d -> %d)\n", sched_before,
           sched_after);
  else
    printf("  [FAIL] sched_count did not increase\n");
}

// ============================================================
//  CASE 11: Bad pointer — sysinfo(0) should return -1, not panic
// ============================================================
static void
test_bad_pointer(void)
{
  printf("\n[Case 11] sysinfo(0) with NULL pointer should return -1\n");
  int ret = sysinfo(0);
  if (ret < 0)
    printf("  [PASS] sysinfo(0) returned %d (error)\n", ret);
  else
    printf("  [FAIL] sysinfo(0) returned %d (expected -1)\n", ret);
}

// ============================================================
//  CASE 12: Child process calls sysinfo independently
// ============================================================
static void
test_child_sysinfo(void)
{
  printf("\n[Case 12] Child process calls sysinfo independently\n");
  int parent_pid = getpid();

  int pid = fork();
  if (pid < 0) {
    printf("  [FAIL] fork\n");
    return;
  }
  if (pid == 0) {
    int child_pid = getpid();
    if (sysinfo(&info) < 0) {
      printf("  [FAIL] sysinfo() failed in child\n");
      exit(1);
    }
    // Child should find itself
    int ci = find_proc(child_pid);
    if (ci >= 0)
      printf("  [PASS] Child (pid=%d) found itself in sysinfo\n", child_pid);
    else
      printf("  [FAIL] Child (pid=%d) not found in sysinfo\n", child_pid);

    // Parent should also be visible
    int pi = find_proc(parent_pid);
    if (pi >= 0)
      printf("  [PASS] Child can see parent (pid=%d) in sysinfo\n", parent_pid);
    else
      printf("  [FAIL] Child cannot see parent (pid=%d)\n", parent_pid);

    exit(0);
  }
  wait(0);
}

// ============================================================
//  CASE 13: dup2-style — dup increases ref, confirm single entry
// ============================================================
static void
test_dup_refcount(void)
{
  printf("\n[Case 13] dup() chain: ref grows with each dup call\n");
  int fd1 = open("README", O_RDONLY);
  if (fd1 < 0) {
    printf("  [SKIP] README not found\n");
    return;
  }

  int fd2 = dup(fd1);
  int fd3 = dup(fd2);
  int mypid = getpid();

  must_sysinfo();

  int found = 0;
  for (int i = 0; i < info.num_open_files; i++) {
    if (info.files[i].type == FD_INODE && pid_in_file_refs(i, mypid) &&
        info.files[i].ref == 3) {
      found = 1;
      printf("  [PASS] Single ftable entry with ref=3 after 2x dup\n");
      break;
    }
  }
  if (!found)
    printf("  [FAIL] Could not find entry with ref=3\n");

  close(fd1);
  close(fd2);
  close(fd3);
}

// ============================================================
//  CASE 14: Pipe + fork — pipe ref shared across processes
// ============================================================
static void
test_pipe_fork(void)
{
  printf("\n[Case 14] pipe + fork: PIPE entry ref=2 in child\n");

  int pfd[2];
  if (pipe(pfd) < 0) {
    printf("  [FAIL] pipe\n");
    return;
  }

  int parent_pid = getpid();
  int pid = fork();
  if (pid < 0) {
    printf("  [FAIL] fork\n");
    close(pfd[0]);
    close(pfd[1]);
    return;
  }

  if (pid == 0) {
    // Child: parent still holds read end, child holds both ends from fork
    must_sysinfo();
    int pipe_ref2 = 0;
    for (int i = 0; i < info.num_open_files; i++) {
      if (info.files[i].type == FD_PIPE && info.files[i].ref >= 2) {
        pipe_ref2 = 1;
        printf("  [Child] PIPE entry ref=%d, pids: ", info.files[i].ref);
        for (int j = 0; j < info.files[i].ref_pid_count; j++)
          printf("%d ", info.files[i].ref_pids[j]);
        printf("\n");
      }
    }
    if (pipe_ref2)
      printf("  [PASS] PIPE entry has ref>=2 after fork\n");
    else
      printf("  [FAIL] No PIPE entry with ref>=2 found\n");
    close(pfd[0]);
    close(pfd[1]);
    exit(0);
  }

  wait(0);
  close(pfd[0]);
  close(pfd[1]);
  (void)parent_pid;
}

// ============================================================
//  MAIN
// ============================================================
int
main(int argc, char *argv[])
{
  printf("========== sysinfotest start ==========\n");

  test_baseline();
  test_open_close();
  test_open_twice_vs_dup();
  test_fork_sharing();
  test_pipe();
  test_open_modes();
  test_exhaust_fd();
  test_multiple_procs();
  test_zombie();
  test_sched_count();
  test_bad_pointer();
  test_child_sysinfo();
  test_dup_refcount();
  test_pipe_fork();

  printf("\n========== sysinfotest done ==========\n");
  exit(0);
}
