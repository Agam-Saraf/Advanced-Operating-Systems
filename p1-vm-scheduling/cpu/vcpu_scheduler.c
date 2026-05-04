#include <libvirt/libvirt.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define MIN(a, b) ((a) < (b) ? a : b)
#define MAX(a, b) ((a) > (b) ? a : b)
#define MAX_DOMAINS 64

int is_exit = 0; // DO NOT MODIFY THIS VARIABLE

void CPUScheduler(virConnectPtr conn, int interval);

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

  // Get the total number of pCpus in the host
  signal(SIGINT, signal_callback_handler);

  while (!is_exit)
  // Run the CpuScheduler function that checks the CPU Usage and sets the pin at
  // an interval of "interval" seconds
  {
    CPUScheduler(conn, interval);
    sleep(interval);
  }

  // Closing the connection
  virConnectClose(conn);
  return 0;
}

static unsigned long long prevCpuTime[MAX_DOMAINS];
static int prevPcpu[MAX_DOMAINS];
static int prevDomainIds[MAX_DOMAINS];
static struct timespec prevTime[MAX_DOMAINS];
static int prevCount = 0;
static int firstRun = 1;

/* COMPLETE THE IMPLEMENTATION */
void CPUScheduler(virConnectPtr conn, int interval) {
  int i, j;
  virNodeInfo nodeInfo;

  if (virNodeGetInfo(conn, &nodeInfo) < 0) {
    fprintf(stderr, "Failed to get node info\n");
    return;
  }
  int nPcpus = (int)(nodeInfo.cpus);
  int *activeDomainIds = NULL;
  int nDomains = virConnectNumOfDomains(conn);
  if (nDomains <= 0)
    return;

  activeDomainIds = malloc(nDomains * sizeof(int));
  if (virConnectListDomains(conn, activeDomainIds, nDomains) < 0) {
    free(activeDomainIds);
    return;
  }

  typedef struct {
    int domainId;
    virDomainPtr dom;
    unsigned long long cpuTime;
    int currentPcpu;
    struct timespec time;
    double usage;
  } VcpuInfo;

  VcpuInfo *vcpus = calloc(nDomains, sizeof(VcpuInfo));
  int vcpuCount = 0;

  for (i = 0; i < nDomains; i++) {
    virDomainPtr dom = virDomainLookupByID(conn, activeDomainIds[i]);
    if (dom == NULL)
      continue;

    virVcpuInfoPtr vcpuInfo = malloc(sizeof(virVcpuInfo));
    int maplen = VIR_CPU_MAPLEN(nPcpus);
    unsigned char *cpumap = calloc(1, maplen);

    if (virDomainGetVcpus(dom, vcpuInfo, 1, cpumap, maplen) < 0) {
      free(vcpuInfo);
      free(cpumap);
      virDomainFree(dom);
      continue;
    }

    vcpus[vcpuCount].domainId = activeDomainIds[i];
    vcpus[vcpuCount].dom = dom;
    vcpus[vcpuCount].cpuTime = vcpuInfo->cpuTime;
    vcpus[vcpuCount].currentPcpu = vcpuInfo->cpu;
    clock_gettime(CLOCK_MONOTONIC, &vcpus[vcpuCount].time);
    vcpus[vcpuCount].usage = 0.0;

    free(vcpuInfo);
    free(cpumap);
    vcpuCount++;
  }

  if (firstRun) {
    for (i = 0; i < vcpuCount; i++) {
      prevDomainIds[i] = vcpus[i].domainId;
      prevCpuTime[i] = vcpus[i].cpuTime;
      prevPcpu[i] = vcpus[i].currentPcpu;
      prevTime[i] = vcpus[i].time;
    }
    prevCount = vcpuCount;
    firstRun = 0;

    for (i = 0; i < vcpuCount; i++)
      virDomainFree(vcpus[i].dom);
    free(vcpus);
    free(activeDomainIds);
    return;
  }

  for (i = 0; i < vcpuCount; i++) {
    unsigned long long delta = 0;
    long long timeDeltaNs = 0;

    for (j = 0; j < prevCount; j++) {
      if (vcpus[i].domainId == prevDomainIds[j]) {
        if (vcpus[i].cpuTime > prevCpuTime[j])
          delta = vcpus[i].cpuTime - prevCpuTime[j];

        long long secDelta =
            (long long)vcpus[i].time.tv_sec - (long long)prevTime[j].tv_sec;
        long long nsecDelta =
            (long long)vcpus[i].time.tv_nsec - (long long)prevTime[j].tv_nsec;
        timeDeltaNs = secDelta * 1000000000LL + nsecDelta;
        break;
      }
    }

    if (timeDeltaNs > 0) {
      vcpus[i].usage = ((double)delta / (double)timeDeltaNs) * 100.0;
    } else {
      vcpus[i].usage = 0.0;
    }
  }

  double *pcpuUsage = calloc(nPcpus, sizeof(double));
  int *pcpuVcpuCount = calloc(nPcpus, sizeof(int));

  for (i = 0; i < vcpuCount; i++) {
    int pc = vcpus[i].currentPcpu;
    if (pc >= 0 && pc < nPcpus) {
      pcpuUsage[pc] += vcpus[i].usage;
      pcpuVcpuCount[pc]++;
    }
  }

  double mean = 0.0;
  for (i = 0; i < nPcpus; i++)
    mean += pcpuUsage[i];
  mean /= nPcpus;

  double variance = 0.0;
  for (i = 0; i < nPcpus; i++) {
    double diff = pcpuUsage[i] - mean;
    variance += diff * diff;
  }
  double stddev = sqrt(variance / nPcpus);

  int maxIter = vcpuCount;
  int iter = 0;
  while (stddev > 5.0 && iter < maxIter) {
    iter++;
    int maxPcpu = 0, minPcpu = 0;
    for (i = 1; i < nPcpus; i++) {
      if (pcpuUsage[i] > pcpuUsage[maxPcpu])
        maxPcpu = i;
      if (pcpuUsage[i] < pcpuUsage[minPcpu])
        minPcpu = i;
    }

    if (maxPcpu == minPcpu)
      break;

    double bestStddev = stddev;
    int bestIdx = -1;
    for (i = 0; i < vcpuCount; i++) {
      if (vcpus[i].currentPcpu == maxPcpu) {
        pcpuUsage[maxPcpu] -= vcpus[i].usage;
        pcpuUsage[minPcpu] += vcpus[i].usage;

        double newMean = 0.0;
        int k;
        for (k = 0; k < nPcpus; k++)
          newMean += pcpuUsage[k];
        newMean /= nPcpus;

        double newVariance = 0.0;
        for (k = 0; k < nPcpus; k++) {
          double d = pcpuUsage[k] - newMean;
          newVariance += d * d;
        }
        double newStddev = sqrt(newVariance / nPcpus);

        if (newStddev < bestStddev) {
          bestStddev = newStddev;
          bestIdx = i;
        }

        pcpuUsage[maxPcpu] += vcpus[i].usage;
        pcpuUsage[minPcpu] -= vcpus[i].usage;
      }
    }

    if (bestIdx < 0)
      break;

    int maplen = VIR_CPU_MAPLEN(nPcpus);
    unsigned char *cpumap = calloc(1, maplen);
    VIR_USE_CPU(cpumap, minPcpu);

    if (virDomainPinVcpu(vcpus[bestIdx].dom, 0, cpumap, maplen) == 0) {
      pcpuUsage[maxPcpu] -= vcpus[bestIdx].usage;
      pcpuUsage[minPcpu] += vcpus[bestIdx].usage;
      vcpus[bestIdx].currentPcpu = minPcpu;
      stddev = bestStddev;
    }
    free(cpumap);
  }

  for (i = 0; i < vcpuCount; i++) {
    prevDomainIds[i] = vcpus[i].domainId;
    prevCpuTime[i] = vcpus[i].cpuTime;
    prevPcpu[i] = vcpus[i].currentPcpu;
    prevTime[i] = vcpus[i].time;
  }
  prevCount = vcpuCount;

  for (i = 0; i < vcpuCount; i++)
    virDomainFree(vcpus[i].dom);
  free(vcpus);
  free(pcpuUsage);
  free(pcpuVcpuCount);
  free(activeDomainIds);
}