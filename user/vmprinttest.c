#include "kernel/types.h" 
#include "user/user.h" 
int 
main(void) 
{ 
    int pid;

    printf("--- Test not printing page table ---\n"); 
    char *argv1[] = { "echo", "Lan 1: Khong in bang trang", 0 };
    
    // 1. Kiểm tra lỗi fork() 
    pid = fork(); 
    if (pid < 0) { 
        fprintf(2, "vmprinttest: fork 1 failed\n"); 
        exit(1); 
    } 
    
    if (pid == 0) { 
        // 2. Kiểm tra lỗi exec() ở tiến trình con 
        exec("echo", argv1); 
        // exec() chỉ trả về nếu nạp tệp thất bại 
        fprintf(2, "vmprinttest: exec 1 failed\n"); 
        exit(1); 
    } 
    
    // 3. Kiểm tra lỗi wait() ở tiến trình cha 
    if (wait(0) < 0) { 
        fprintf(2, "vmprinttest: wait 1 failed\n"); 
        exit(1); 
    }

    wait(0); 
    
    printf("\n--- Test enabling vmprint ---\n"); 
    setvmprint(); // System Call set flag vmprint_on = 1 
    char *argv2[] = { "echo", "Lan 2: Se in bang trang!", 0 }; 
    exec("echo", argv2);  
    fprintf(2, "vmprinttest: exec 2 failed\\n");
    exit(1); 
}