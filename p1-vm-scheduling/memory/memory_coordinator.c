#include <libvirt/libvirt.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MIN(a, b) ((a) < (b) ? a : b)
#define MAX(a, b) ((a) > (b) ? a : b)
#define MB_TO_KB(x) ((x) * 1024ULL)
#define KB_TO_MB(x) ((double)(x) / 1024.0)
#define MIN_UNUSED_MB 100
#define LOW_UNUSED_MB 150
#define HIGH_UNUSED_MB 200
#define HOST_RESERVE_MB 200
#define STEP_MB 100

int is_exit = 0; // DO NOT MODIFY THE VARIABLE

void MemoryScheduler(virConnectPtr conn, int interval);

/*
DO NOT CHANGE THE FOLLOWING FUNCTION
*/
void signal_callback_handler() {
  printf("Caught Signal");
  is_exit = 1;
}

/*
DO NOT CHANGE THE FOLLOWING FUNCTION
*/
int main(int argc, char *argv[]) {
  virConnectPtr conn;

  if (argc != 2) {
    printf("Incorrect number of arguments\n");
    return 0;
  }

  // Gets the interval passes as a command line argument and sets it as the
  // STATS_PERIOD for collection of balloon memory statistics of the domains
  int interval = atoi(argv[1]);

  conn = virConnectOpen("qemu:///system");
  if (conn == NULL) {
    fprintf(stderr, "Failed to open connection\n");
    return 1;
  }

  signal(SIGINT, signal_callback_handler);

  while (!is_exit) {
    // Calls the MemoryScheduler function after every 'interval' seconds
    MemoryScheduler(conn, interval);
    sleep(interval);
  }

  // Close the connection
  virConnectClose(conn);
  return 0;
}

/*
COMPLETE THE IMPLEMENTATION
*/
void MemoryScheduler(virConnectPtr conn, int interval) {
  int i;
  virDomainPtr *domains = NULL;
  int nDomains =
      virConnectListAllDomains(conn, &domains, VIR_CONNECT_LIST_DOMAINS_ACTIVE);

  if (nDomains <= 0 || domains == NULL)
    return;

  typedef struct {
    virDomainPtr dom;
    unsigned long long actual;
    unsigned long long unused;
    unsigned long long maxMem;
    int valid;
  } VMInfo;

  VMInfo *vms = calloc(nDomains, sizeof(VMInfo));

  for (i = 0; i < nDomains; i++) {
    vms[i].dom = domains[i];
    vms[i].valid = 0;

    virDomainSetMemoryStatsPeriod(domains[i], 1, VIR_DOMAIN_AFFECT_LIVE);

    virDomainMemoryStatStruct stats[VIR_DOMAIN_MEMORY_STAT_NR];
    int nStats =
        virDomainMemoryStats(domains[i], stats, VIR_DOMAIN_MEMORY_STAT_NR, 0);
    if (nStats < 0)
      continue;

    unsigned long long actual = 0, unused = 0;
    int gotActual = 0, gotUnused = 0;
    int j;

    for (j = 0; j < nStats; j++) {
      if (stats[j].tag == VIR_DOMAIN_MEMORY_STAT_ACTUAL_BALLOON) {
        actual = stats[j].val;
        gotActual = 1;
      }
      if (stats[j].tag == VIR_DOMAIN_MEMORY_STAT_UNUSED) {
        unused = stats[j].val;
        gotUnused = 1;
      }
    }

    if (gotActual && gotUnused) {
      vms[i].actual = actual;
      vms[i].unused = unused;
      vms[i].maxMem = virDomainGetMaxMemory(domains[i]);
      vms[i].valid = 1;
    }
  }

  unsigned long long hostFreeMem = virNodeGetFreeMemory(conn);
  hostFreeMem /= 1024ULL;

  for (i = 0; i < nDomains; i++) {
    if (!vms[i].valid)
      continue;

    double unusedMB = KB_TO_MB(vms[i].unused);
    if (unusedMB >= LOW_UNUSED_MB)
      continue;

    unsigned long long target_give = MB_TO_KB(HIGH_UNUSED_MB) - vms[i].unused;
    unsigned long long giveKB = MIN(MB_TO_KB(STEP_MB), target_give);

    if (vms[i].actual + giveKB > vms[i].maxMem)
      giveKB = vms[i].maxMem - vms[i].actual;
    if (giveKB == 0)
      continue;

    unsigned long long remaining = giveKB;
    int j;
    for (j = 0; j < nDomains && remaining > 0; j++) {
      if (j == i || !vms[j].valid)
        continue;
      double jUnusedMB = KB_TO_MB(vms[j].unused);
      if (jUnusedMB <= HIGH_UNUSED_MB)
        continue;

      unsigned long long canTake = vms[j].unused - MB_TO_KB(HIGH_UNUSED_MB);
      unsigned long long takeKB = MIN(canTake, remaining);
      takeKB = MIN(takeKB, MB_TO_KB(STEP_MB));
      if (takeKB == 0)
        continue;

      unsigned long long newActualJ = vms[j].actual - takeKB;
      virDomainSetMemory(vms[j].dom, newActualJ);
      vms[j].actual = newActualJ;
      vms[j].unused -= takeKB;

      remaining -= takeKB;
    }

    if (remaining > 0) {
      double hostFreeMB = KB_TO_MB(hostFreeMem);
      if (hostFreeMB > HOST_RESERVE_MB + STEP_MB) {
        unsigned long long fromHost = remaining;
        if (KB_TO_MB(fromHost) > hostFreeMB - HOST_RESERVE_MB)
          fromHost =
              MB_TO_KB((unsigned long long)(hostFreeMB - HOST_RESERVE_MB));
        remaining -= fromHost;
        hostFreeMem -= fromHost;
      }
    }

    unsigned long long given = giveKB - remaining;
    if (given > 0) {
      unsigned long long newActual = vms[i].actual + given;
      virDomainSetMemory(vms[i].dom, newActual);
      vms[i].actual = newActual;
    }
  }

  for (i = 0; i < nDomains; i++) {
    if (!vms[i].valid)
      continue;

    double unusedMB = KB_TO_MB(vms[i].unused);
    if (unusedMB <= HIGH_UNUSED_MB)
      continue;

    unsigned long long reclaimKB = MB_TO_KB(STEP_MB);
    unsigned long long maxReclaim = vms[i].unused - MB_TO_KB(HIGH_UNUSED_MB);
    reclaimKB = MIN(reclaimKB, maxReclaim);
    if (reclaimKB == 0)
      continue;

    unsigned long long newActual = vms[i].actual - reclaimKB;
    virDomainSetMemory(vms[i].dom, newActual);
    vms[i].actual = newActual;
  }

  for (i = 0; i < nDomains; i++)
    virDomainFree(domains[i]);
  free(domains);
  free(vms);
}