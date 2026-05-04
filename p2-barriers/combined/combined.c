#include <mpi.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/time.h>

static int gtmp_thread_count;
static volatile int gtmp_arrived_count;
static volatile int gtmp_global_sense;
static int *gtmp_local_senses;

static int gtmpi_num_procs;
static int gtmpi_rank;
static int gtmpi_log_p;

void combined_init(int argc, char **argv, int num_threads) {
  int provided;
  MPI_Init_thread(&argc, &argv, MPI_THREAD_FUNNELED, &provided);
  MPI_Comm_size(MPI_COMM_WORLD, &gtmpi_num_procs);
  MPI_Comm_rank(MPI_COMM_WORLD, &gtmpi_rank);

  int p = 1;
  gtmpi_log_p = 0;
  while (p < gtmpi_num_procs) {
    p *= 2;
    gtmpi_log_p++;
  }

  gtmp_thread_count = num_threads;
  gtmp_arrived_count = num_threads;
  gtmp_global_sense = 1;
  gtmp_local_senses = (int *)malloc(num_threads * sizeof(int));
  for (int i = 0; i < num_threads; i++) {
    gtmp_local_senses[i] = 1;
  }

  omp_set_dynamic(0);
  omp_set_num_threads(num_threads);
}

void mpi_barrier_internal() {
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

void combined_barrier() {
  int tid = omp_get_thread_num();
  gtmp_local_senses[tid] = !gtmp_local_senses[tid];
  int my_sense = gtmp_local_senses[tid];

  int remaining;
#pragma omp atomic capture
  remaining = --gtmp_arrived_count;

  if (remaining == 0) {
    gtmp_arrived_count = gtmp_thread_count;

    mpi_barrier_internal();

    gtmp_global_sense = my_sense;
  } else {
    while (gtmp_global_sense != my_sense)
      ;
  }
}

void combined_finalize() {
  free(gtmp_local_senses);
  MPI_Finalize();
}

int main(int argc, char **argv) {
  if (argc < 2) {
    return 1;
  }
  int num_threads = atoi(argv[1]);

  combined_init(argc, argv, num_threads);

  int num_iter = 10000;

  struct timeval start, end;
  MPI_Barrier(MPI_COMM_WORLD);
  gettimeofday(&start, NULL);

#pragma omp parallel shared(num_threads)
  {
    for (int i = 0; i < num_iter; i++) {
      combined_barrier();
    }
  }

  gettimeofday(&end, NULL);
  if (gtmpi_rank == 0) {
    double elapsed =
        (end.tv_sec - start.tv_sec) * 1000000.0 + (end.tv_usec - start.tv_usec);
    printf("%f\n", elapsed / num_iter);
  }

  combined_finalize();
  return 0;
}
