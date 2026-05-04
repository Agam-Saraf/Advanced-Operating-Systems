#include "gtmpi.h"
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

static int gtmpi_num_procs;
static int gtmpi_rank;
static int gtmpi_log_p;

void gtmpi_init(int num_processes) {
  gtmpi_num_procs = num_processes;
  MPI_Comm_rank(MPI_COMM_WORLD, &gtmpi_rank);

  int p = 1;
  gtmpi_log_p = 0;
  while (p < num_processes) {
    p *= 2;
    gtmpi_log_p++;
  }
}

void gtmpi_barrier() {
  int P = gtmpi_num_procs;
  int vpid = gtmpi_rank;
  int msg = 1;

  for (int k = 0; k < gtmpi_log_p; k++) {
    int partner_send = (vpid + (1 << k)) % P;
    int partner_recv = (vpid - (1 << k) + P) % P;

    MPI_Send(&msg, 1, MPI_INT, partner_send, k, MPI_COMM_WORLD);
    MPI_Recv(&msg, 1, MPI_INT, partner_recv, k, MPI_COMM_WORLD,
             MPI_STATUS_IGNORE);
  }
}

void gtmpi_finalize() {}
