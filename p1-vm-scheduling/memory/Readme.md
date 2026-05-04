# Memory Coordinator Algorithm
I implemented a memory coordinator that dynamically adjusts each virtual machine's (VM) balloon size to efficiently manage memory allocation. My code ensures that VMs with increasing memory demands receive additional capacity from either idling VMs or the host system, while safely reclaiming surplus memory from VMs that have an excess. This process occurs periodically every `interval` seconds using gradual steps to prioritize stability.

During each interval, my code collects memory statistics, retrieving the current balloon allocation and unused capacity for each running VM, alongside the host's free memory. 

My algorithm enforces strict thresholds and safety margins matching the requirements: the host must always maintain a reserve of at least 200 MB of free memory, and modifications to balloon sizes are capped at discrete steps of 100 MB per interval to avoid sudden instability or application crashes.

My memory distribution logic operates in two main phases:

1. **Phase 1: Assisting "Starving" VMs**
   I identify any VM whose unused memory falls below 150 MB. For each of these VMs, my code calculates the extra memory needed (capped at my 100 MB step limit). 
   - I first attempt to draw this memory from **donor VMs**, other VMs that currently hold over 200 MB of unused memory. I sequentially shrink their balloons, ensuring their unused memory always stays strictly over 100 MB.
   - If donor VMs cannot fulfill the required amount, I fall back to utilizing **host memory**, provided the host has sufficient reserves safely above the 200 MB baseline.
   - Once I have allocated enough memory, I inflate the starving VM's balloon.

2. **Phase 2: Reclaiming Excess Memory**
   After I ensure all VMs have sufficient memory, I iterate over the remaining VMs to identify any that hold more than 200 MB of unused memory. I act to reclaim up to 100 MB of this excess per interval from each overgrown VM by shrinking its balloon, keeping its unused allocation strictly above the 100 MB safety baseline.

Ultimately, my code provides a self-balancing memory coordination system that handles sudden workload spikes while avoiding aggressive thrashing.