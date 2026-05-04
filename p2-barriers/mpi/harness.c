#include "gtmpi.h"
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

int main(int argc, char **argv) {
  int num_processes, num_rounds = 10000;

  MPI_Init(&argc, &argv);

  if (argc < 2) {
    fprintf(stderr, "Usage: ./harness [NUM_PROCS]\n");
    exit(EXIT_FAILURE);
  }

  num_processes = strtol(argv[1], NULL, 10);

  gtmpi_init(num_processes);

  int rank;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);

  struct timeval start, end;
  MPI_Barrier(MPI_COMM_WORLD);
  gettimeofday(&start, NULL);

  int k;
  for (k = 0; k < num_rounds; k++) {
    gtmpi_barrier();
  }

  gettimeofday(&end, NULL);
  if (rank == 0) {
    double elapsed =
        (end.tv_sec - start.tv_sec) * 1000000.0 + (end.tv_usec - start.tv_usec);
    printf("%f\n", elapsed / num_rounds);
  }

  gtmpi_finalize();

  MPI_Finalize();

  return 0;
}
