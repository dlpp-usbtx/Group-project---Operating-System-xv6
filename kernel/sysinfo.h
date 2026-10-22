#ifndef _SYSINFO_H_
#define _SYSINFO_H_

#include "types.h" 
#include "param.h"

struct open_file_info {
    short type;
    char readable;           // Readable flag (1: readable, 0: not)
    char writable;           // (1: writable, 0: not)
    char ref;                // Reference count
    short ref_pids[NPROC];    // List of PIDs referencing this open file
    short ref_pid_count;      // Num of procs referencing this file
};

struct proc_info {
    int pid;                
    char state;              // Process state
    int parent_pid;         // Parent process ID
    int sched_count;        // Number of times scheduled onto CPU
    char open_fds[NOFILE];   // Array of open FDs
    char num_open_files;     // Total number of open files for this process
};

struct sysinfo {
    
    int num_open_files;                     // Total number of open files system-wide
    struct open_file_info files[NFILE];     // Detailed information for each open file (NFILE = 100)

    int num_active_procs;                   // Total number of active processes (state != UNUSED)
    struct proc_info procs[NPROC];          // Detailed information for each active process (NPROC = 64)

};

#endif // _SYSINFO_H_
