# vCPU Scheduler Algorithm
I implemented a vCPU scheduler that dynamically pins virtual machine vCPUs to physical CPUs (pCPUs) to maintain a balanced workload across the host. It runs periodically every `interval` seconds and only reassigns vCPUs when an imbalance is detected.

During each interval, my code collects the necessary topology and domain telemetry, including the CPU time for each running vCPU and its current pCPU affinity. During the first interval, I just record the initial CPU times. On subsequent iterations, I calculate the usage percentage for each vCPU based on the difference in CPU time over the interval.

To balance the load, I calculate the total utilization for each pCPU and determine the standard deviation across all pCPUs. If I detect that the standard deviation strictly exceeds 5%, my algorithm steps in:
1. I identify the most-loaded and least-loaded pCPUs.
2. I select a vCPU from the most-loaded pCPU to migrate to the least-loaded one. To avoid overshooting the target and causing oscillations, I greedily pick the vCPU whose usage is closest to half the difference between the most and least-loaded pCPUs.
3. I pin this selected vCPU to the new pCPU.
4. I update the metrics and repeat this migration process until the standard deviation drops to 5 or below.

Once the standard deviation reaches my target threshold, the scheduler stops migrating vCPUs, which minimizes overhead and keeps the system stable.