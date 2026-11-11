#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
  if (argc < 2) {
    printf("usage: ptprint command [args...]\n");
    exit(1);
  }

  setvmprint();
  exec(argv[1], &argv[1]);
  printf("ptprint: exec failed\n");
  exit(1);
}
