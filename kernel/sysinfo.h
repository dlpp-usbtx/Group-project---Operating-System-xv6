#include "types.h" 
#include "param.h"

struct fileinfo {
    short type;
    int readable;
    int writable;
    int ref;
    int ref_pids[NPROC];
    int ref_pid_count;
};

struct procinfo {
    int pid;
    int state;
    int parent_pid;
    int sched_count;
    
}