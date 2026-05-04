#include "gtmp.h"
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

int main(int argc, char **argv) {
  int num_threads, num_iter = 10000;

  if (argc < 2) {
    fprintf(stderr, "Usage: ./harness [NUM_THREADS]\n");
    exit(EXIT_FAILURE);
  }
  num_threads = strtol(argv[1], NULL, 10);

  omp_set_dynamic(0);
  if (omp_get_dynamic())
    printf("Warning: dynamic adjustment of threads has been set\n");

  omp_set_num_threads(num_threads);

  gtmp_init(num_threads);

  struct timeval start, end;
  gettimeofday(&start, NULL);

#pragma omp parallel shared(num_threads)
  {
    int i;
    for (i = 0; i < num_iter; i++) {
      gtmp_barrier();
    }
  }

  gettimeofday(&end, NULL);
  double elapsed =
      (end.tv_sec - start.tv_sec) * 1000000.0 + (end.tv_usec - start.tv_usec);
  printf("%f\n", elapsed / num_iter);

  gtmp_finalize();

  return 0;
}
