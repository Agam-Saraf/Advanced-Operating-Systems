#include "gtmp.h"
#include <omp.h>
#include <stdlib.h>

typedef struct {
  volatile int child_not_ready[4];
  int have_child[4];
  volatile int parentsense;
  int dummy[14];
} node_t;

static node_t *gtmp_nodes;
static int *gtmp_local_sense2;
static int gtmp_num_threads2;

void gtmp_init(int num_threads) {
  gtmp_num_threads2 = num_threads;
  gtmp_nodes = (node_t *)malloc(num_threads * sizeof(node_t));
  gtmp_local_sense2 = (int *)malloc(num_threads * sizeof(int));

  for (int i = 0; i < num_threads; i++) {
    gtmp_local_sense2[i] = 1;
    gtmp_nodes[i].parentsense = 0;
    for (int j = 0; j < 4; j++) {
      gtmp_nodes[i].child_not_ready[j] = 0;
      gtmp_nodes[i].have_child[j] = 0;
      if (4 * i + j + 1 < num_threads) {
        gtmp_nodes[i].have_child[j] = 1;
      }
    }
  }
}

void gtmp_barrier() {
  int tid = omp_get_thread_num();
  int sense = gtmp_local_sense2[tid];

  for (int j = 0; j < 4; j++) {
    if (gtmp_nodes[tid].have_child[j]) {
      while (gtmp_nodes[tid].child_not_ready[j] != sense)
        ;
    }
  }

  if (tid != 0) {
    int parent = (tid - 1) / 4;
    int child_idx = (tid - 1) % 4;
    gtmp_nodes[parent].child_not_ready[child_idx] = sense;

    while (gtmp_nodes[tid].parentsense != sense)
      ;
  }

  for (int j = 0; j < 4; j++) {
    if (gtmp_nodes[tid].have_child[j]) {
      int child = 4 * tid + j + 1;
      gtmp_nodes[child].parentsense = sense;
    }
  }

  gtmp_local_sense2[tid] = !sense;
}

void gtmp_finalize() {
  free(gtmp_nodes);
  free(gtmp_local_sense2);
}
