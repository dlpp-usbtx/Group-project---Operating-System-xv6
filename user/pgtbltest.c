#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/riscv.h"
#include "user/user.h"

char *testname = "???";

void
err(char *why)
{
  printf("pgtbltest: %s failed: %s, pid=%d\n", testname, why, getpid());
  exit(1);
}

void
pgaccess_test()
{
  char *buf;
  unsigned int abits = 0;
  
  printf("pgaccess_test starting\n");
  testname = "pgaccess_test";
  
  buf = malloc(32 * PGSIZE);
  if (buf == 0)
    err("malloc failed");

  if (pgaccess(buf, 32, &abits) < 0)
    err("sys_pgaccess failed on initial call");

  if (pgaccess(buf, 32, &abits) < 0)
    err("sys_pgaccess failed on second call");
  if (abits != 0)
    err("bits were not cleared after the first call");

  buf[PGSIZE * 1] += 1;
  buf[PGSIZE * 2] += 1;
  buf[PGSIZE * 30] += 1;

  if (pgaccess(buf, 32, &abits) < 0)
    err("sys_pgaccess failed after touching pages");

  if (abits != ((1 << 1) | (1 << 2) | (1 << 30)))
    err("incorrect access bits set");

  if (pgaccess(buf, 32, &abits) < 0 || abits != 0)
    err("access bits were not cleared after reporting");

  volatile char readback = buf[PGSIZE * 5];
  (void)readback;
  if (pgaccess(buf, 32, &abits) < 0 || abits != (1 << 5))
    err("read access did not set the corresponding bit");

  if (pgaccess((void *)MAXVA, 1, &abits) == 0)
    err("did not return -1 for an unmapped page");

  if (pgaccess(buf, 65, &abits) == 0)
    err("did not return -1 when exceeding max pages limit");

  if (pgaccess(buf, 32, (void *)0) == 0)
    err("did not return -1 with invalid abits pointer");

  free(buf);
  printf("pgaccess_test: OK\n");
}

int
main(int argc, char *argv[])
{
  pgaccess_test();
  printf("pgtbltest: all tests succeeded\n");
  exit(0);
}