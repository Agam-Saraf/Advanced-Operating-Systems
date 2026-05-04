#include "gtmp.h"
#include <omp.h>
#include <stdlib.h>

static int gtmp_num_threads;
static volatile int gtmp_count;
static volatile int gtmp_global_sense;
static int *gtmp_local_senses;

void gtmp_init(int num_threads) {
  gtmp_num_threads = num_threads;
  gtmp_count = num_threads;
  gtmp_global_sense = 1;
  gtmp_local_senses = (int *)malloc(num_threads * sizeof(int));
  for (int i = 0; i < num_threads; i++) {
    gtmp_local_senses[i] = 1;
  }
}

void gtmp_barrier() {
  int tid = omp_get_thread_num();
  gtmp_local_senses[tid] = !gtmp_local_senses[tid];
  int my_sense = gtmp_local_senses[tid];

  int remaining;
#pragma omp atomic capture
  remaining = --gtmp_count;

  if (remaining == 0) {
    gtmp_count = gtmp_num_threads;
    gtmp_global_sense = my_sense;
  } else {
    while (gtmp_global_sense != my_sense)
      ;
  }
}

void gtmp_finalize() { free(gtmp_local_senses); }
