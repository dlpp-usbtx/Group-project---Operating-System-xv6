#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if (argc < 2) {
    printf("usage: ptprint command [args...]\n");
    exit(1);
  }

  int pid = fork();
  if (pid < 0) { 
    printf("ptprint: fork failed\n"); 
    exit(1); 
  }

  if (pid == 0) {
    setvmprint();
    exec(argv[1], &argv[1]);
    printf("ptprint: exec failed\n");
    exit(1);
  }
  int status;

  if (wait(&status) != pid) {
    printf("ptprint: wait failed\n");
    exit(1);
  }

  exit(status);
}
