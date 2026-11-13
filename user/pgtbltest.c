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

void
pgaccess_edge_test()
{
  char *pages;
  uint64 bits = 0;

  testname = "pgaccess_edge_test";
  pages = malloc(64 * PGSIZE);
  // allocate 64 pages
  if (pages == 0)
    err("64-page allocation failed");

  for (int i = 0; i < 64; i++)
    pages[i * PGSIZE] = 0;
  if (pgaccess(pages, 64, &bits) < 0)
    err("64-page scan failed");
  if (pgaccess(pages, 64, &bits) < 0 || bits != 0)
    err("64-page access bits were not cleared");

  pages[63 * PGSIZE] = 1;
  if (pgaccess(pages, 64, &bits) < 0 || bits != (1ULL << 63))
    err("bit 63 was not reported by a 64-page scan");
  // reject zero or negative page counts
  if (pgaccess(pages, 0, &bits) == 0 ||
      pgaccess(pages, -1, &bits) == 0)
    err("zero or negative page count was accepted");
  // accept valid page counts around byte boundaries
  if (pgaccess(pages, 1, &bits) < 0 ||
      pgaccess(pages, 8, &bits) < 0 ||
      pgaccess(pages, 9, &bits) < 0)
    err("valid page-count boundary was rejected");

  char *result_pages = malloc(3 * PGSIZE);
  // allocate 3 pages for the result buffer
  if (result_pages == 0)
    err("result-buffer allocation failed");

  char *aligned = (char *)PGROUNDUP((uint64)result_pages);
  char *crossing = aligned + PGSIZE - 4;
  if (pgaccess(pages, 64, &bits) < 0)
    err("could not clear access bits");

  pages[0] = 1;
  pages[63 * PGSIZE] = 2;
  memset(crossing, 0, sizeof(bits));
  // verify the result can be copied across a page boundary
  if (pgaccess(pages, 64, crossing) < 0)
    err("result buffer crossing a page boundary was rejected");
  memmove(&bits, crossing, sizeof(bits));
  if (bits != ((1ULL << 0) | (1ULL << 63)))
    err("incorrect result across page boundary");

  free(result_pages);
  free(pages);
  printf("pgaccess_edge_test: OK\n");
}

int
main(int argc, char *argv[])
{
  pgaccess_test();
  pgaccess_edge_test();
  printf("pgtbltest: all tests succeeded\n");
  exit(0);
}