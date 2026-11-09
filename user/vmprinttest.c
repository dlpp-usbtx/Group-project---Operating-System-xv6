#include "kernel/types.h" 
#include "user/user.h" 
int 
main(void) 
{ 
    printf("--- Test not printing page table ---\n"); 
    char *argv1[] = { "echo", "Lan 1: Khong in bang trang", 0 }; 
    if(fork() == 0){ 
        exec("echo", argv1); 
        exit(0); 
    } 
    wait(0); 
    
    printf("\n--- Test enabling vmprint ---\n"); 
    setvmprint(); // System Call set flag vmprint_on = 1 
    char *argv2[] = { "echo", "Lan 2: Se in bang trang!", 0 }; 
    exec("echo", argv2);  
    exit(0); 
}