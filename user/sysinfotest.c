#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/sysinfo.h"

void
print_sysinfo(struct sysinfo *info)
{
  printf("\n=================== SYSTEM INFO REPORT ===================\n");
  printf("1. OPEN FILES SYSTEM-WIDE: %d\n", info->num_open_files);
  for(int i = 0; i < info->num_open_files; i++){
    printf("  [File %d] Type: %d, Read: %d, Write: %d, Ref: %d | Ref PIDs (%d): ", 
            i, info->files[i].type, info->files[i].readable, 
            info->files[i].writable, info->files[i].ref, info->files[i].ref_pid_count);
    for(int j = 0; j < info->files[i].ref_pid_count; j++){
      printf("%d ", info->files[i].ref_pids[j]);
    }
    printf("\n");
  }

  printf("\n2. ACTIVE PROCESSES: %d\n", info->num_active_procs);
  for(int i = 0; i < info->num_active_procs; i++){
    printf("  [Proc %d] PID: %d, PPID: %d, State: %d, SchedCount: %d | Open FDs (%d): ", 
            i, info->procs[i].pid, info->procs[i].parent_pid, 
            info->procs[i].state, info->procs[i].sched_count, info->procs[i].num_open_files);
    for(int fd = 0; fd < info->procs[i].num_open_files; fd++){
      printf("%d ", info->procs[i].open_fds[fd]);
    }
    printf("\n");
  }
  printf("==========================================================\n\n");
}

static struct sysinfo info;

int
main(int argc, char *argv[])
{

  printf("--- Scenario 1: Initial sysinfo Call ---\n");
  if(sysinfo(&info) < 0){
    printf("sysinfo system call failed!\n");
    exit(1);
  }
  print_sysinfo(&info);

  printf("--- Scenario 2: Forking & Opening File ---\n");
  int fd = open("README", O_RDONLY);
  
  int pid = fork();
  if(pid == 0){
    // Child Process
    sysinfo(&info);
    printf(">>> Child Process (PID %d) Sysinfo Output:\n", getpid());
    print_sysinfo(&info);
    if(fd >= 0) close(fd);
    exit(0);
  } else {
    // Parent Process
    wait(0);
    if(fd >= 0) close(fd);
  }

  printf("All test scenarios completed successfully!\n");
  exit(0);
}