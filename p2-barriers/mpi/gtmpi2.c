#include "gtmpi.h"
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

static int gtmpi_num_procs2;
static int gtmpi_rank2;

void gtmpi_init(int num_processes) {
  gtmpi_num_procs2 = num_processes;
  MPI_Comm_rank(MPI_COMM_WORLD, &gtmpi_rank2);
}

void gtmpi_barrier() {
  int msg = 1;
  int rank = gtmpi_rank2;
  int num_procs = gtmpi_num_procs2;

  for (int i = 1; i <= 4; i++) {
    int child = 4 * rank + i;
    if (child < num_procs) {
      MPI_Recv(&msg, 1, MPI_INT, child, 1, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    }
  }

  if (rank != 0) {
    int parent = (rank - 1) / 4;
    MPI_Send(&msg, 1, MPI_INT, parent, 1, MPI_COMM_WORLD);
  }

  if (rank != 0) {
    int parent = (rank - 1) / 4;
    MPI_Recv(&msg, 1, MPI_INT, parent, 2, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
  }

  for (int i = 1; i <= 4; i++) {
    int child = 4 * rank + i;
    if (child < num_procs) {
      MPI_Send(&msg, 1, MPI_INT, child, 2, MPI_COMM_WORLD);
    }
  }
}

void gtmpi_finalize() {}
