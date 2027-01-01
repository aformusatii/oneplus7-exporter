# Metrics

All values are exported as Prometheus text format. Metrics are emitted only
when their source file is readable and parseable; missing sources and excluded
sensor readings are skipped. Standard `node_*` names follow node_exporter naming
so existing dashboards and alerts can be reused.

## CPU and system

| Metric | Type | Unit | Source | Meaning |
| --- | --- | --- | --- | --- |
| `node_cpu_seconds_total{cpu,mode}` | counter | seconds | `/proc/stat` | CPU time per core and mode (`user`, `nice`, `system`, `idle`, `iowait`, `irq`, `softirq`, `steal`), divided by `SC_CLK_TCK`. |
| `node_boot_time_seconds` | gauge | seconds | `/proc/stat` `btime` | System boot time since the Unix epoch. |
| `node_context_switches_total` | counter | count | `/proc/stat` `ctxt` | Context switches since boot. |
| `node_forks_total` | counter | count | `/proc/stat` `processes` | Forks since boot. |
| `node_procs_running` | gauge | count | `/proc/stat` `procs_running` | Runnable processes. |
| `node_procs_blocked` | gauge | count | `/proc/stat` `procs_blocked` | Processes blocked on I/O. |
| `node_time_seconds` | gauge | seconds | `clock_gettime(CLOCK_REALTIME)` | Current Unix time. |
| `node_cpu_scaling_frequency_hertz{cpu}` | gauge | hertz | `/sys/devices/system/cpu/cpuN/cpufreq/scaling_cur_freq` | Current CPU frequency (source is kHz, converted to Hz). |
| `node_load1`, `node_load5`, `node_load15` | gauge | tasks | `/proc/loadavg` | 1, 5 and 15 minute load averages. |
| `node_uname_info{machine,nodename,release,sysname}` | gauge | info | `uname(2)` | Kernel identity, value 1. `nodename` is reported as `oneplus7`. |

## Memory and pressure

| Metric | Type | Unit | Source | Meaning |
| --- | --- | --- | --- | --- |
| `node_memory_MemTotal_bytes` | gauge | bytes | `/proc/meminfo` `MemTotal` | Total usable RAM. |
| `node_memory_MemFree_bytes` | gauge | bytes | `/proc/meminfo` `MemFree` | Free RAM. |
| `node_memory_MemAvailable_bytes` | gauge | bytes | `/proc/meminfo` `MemAvailable` | Estimated RAM available for new work. |
| `node_memory_Buffers_bytes` | gauge | bytes | `/proc/meminfo` `Buffers` | Kernel buffer cache. |
| `node_memory_Cached_bytes` | gauge | bytes | `/proc/meminfo` `Cached` | Page cache. |
| `node_memory_Shmem_bytes` | gauge | bytes | `/proc/meminfo` `Shmem` | Shared memory. |
| `node_memory_SReclaimable_bytes` | gauge | bytes | `/proc/meminfo` `SReclaimable` | Reclaimable slab memory. |
| `node_memory_SwapTotal_bytes` | gauge | bytes | `/proc/meminfo` `SwapTotal` | Total swap. |
| `node_memory_SwapFree_bytes` | gauge | bytes | `/proc/meminfo` `SwapFree` | Free swap. |
| `node_vmstat_oom_kill` | counter | count | `/proc/vmstat` `oom_kill` | OOM kills since boot. |
| `node_pressure_cpu_waiting_seconds_total` | counter | seconds | `/proc/pressure/cpu` `some total` | Time tasks waited for CPU. |
| `node_pressure_memory_waiting_seconds_total` | counter | seconds | `/proc/pressure/memory` `some total` | Time tasks waited for memory. |
| `node_pressure_memory_stalled_seconds_total` | counter | seconds | `/proc/pressure/memory` `full total` | Time all tasks were stalled on memory. |
| `node_pressure_io_waiting_seconds_total` | counter | seconds | `/proc/pressure/io` `some total` | Time tasks waited for I/O. |
| `node_pressure_io_stalled_seconds_total` | counter | seconds | `/proc/pressure/io` `full total` | Time all tasks were stalled on I/O. |

## Disk, network and filesystem

| Metric | Type | Unit | Source | Meaning |
| --- | --- | --- | --- | --- |
| `node_disk_reads_completed_total{device="sda"}` | counter | operations | `/proc/diskstats` | Completed reads on `sda`. |
| `node_disk_read_bytes_total{device="sda"}` | counter | bytes | `/proc/diskstats` | Bytes read on `sda` (sectors times 512). |
| `node_disk_writes_completed_total{device="sda"}` | counter | operations | `/proc/diskstats` | Completed writes on `sda`. |
| `node_disk_written_bytes_total{device="sda"}` | counter | bytes | `/proc/diskstats` | Bytes written on `sda` (sectors times 512). |
| `node_disk_io_time_seconds_total{device="sda"}` | counter | seconds | `/proc/diskstats` | Time `sda` had I/O in progress. |
| `node_network_receive_bytes_total{device}` | counter | bytes | `/proc/net/dev` | Bytes received on `wlan0` or `docker0`. |
| `node_network_receive_errs_total{device}` | counter | packets | `/proc/net/dev` | Receive errors on `wlan0` or `docker0`. |
| `node_network_receive_drop_total{device}` | counter | packets | `/proc/net/dev` | Receive drops on `wlan0` or `docker0`. |
| `node_network_transmit_bytes_total{device}` | counter | bytes | `/proc/net/dev` | Bytes transmitted on `wlan0` or `docker0`. |
| `node_network_transmit_errs_total{device}` | counter | packets | `/proc/net/dev` | Transmit errors on `wlan0` or `docker0`. |
| `node_network_transmit_drop_total{device}` | counter | packets | `/proc/net/dev` | Transmit drops on `wlan0` or `docker0`. |
| `node_filesystem_size_bytes{device="data",fstype="ext4",mountpoint="/data"}` | gauge | bytes | `statvfs("/")` | Filesystem size for the chroot root on Android `/data`. |
| `node_filesystem_free_bytes{device="data",fstype="ext4",mountpoint="/data"}` | gauge | bytes | `statvfs("/")` | Free filesystem bytes. |
| `node_filesystem_avail_bytes{device="data",fstype="ext4",mountpoint="/data"}` | gauge | bytes | `statvfs("/")` | Free bytes available to unprivileged users. |
| `node_filesystem_files{device="data",fstype="ext4",mountpoint="/data"}` | gauge | inodes | `statvfs("/")` | Total inodes. |
| `node_filesystem_files_free{device="data",fstype="ext4",mountpoint="/data"}` | gauge | inodes | `statvfs("/")` | Free inodes. |
| `node_filesystem_readonly{device="data",fstype="ext4",mountpoint="/data"}` | gauge | boolean | `statvfs("/")` | 1 if the filesystem is mounted read-only, otherwise 0. |

## Thermal and power

| Metric | Type | Unit | Source | Meaning |
| --- | --- | --- | --- | --- |
| `phone_temperature_celsius{group,sensor}` | gauge | degrees Celsius | `/sys/class/thermal/thermal_zone*/temp` | Mapped sensor temperature (millidegrees divided by 1000), only for -30..150 C. |
| `phone_throttle_level{device}` | gauge | level | `/sys/class/thermal/cooling_device*/cur_state` | Cooling device state for mapped CPUs and GPU. |
| `phone_gpu_busy_ratio` | gauge | ratio | `/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage` | GPU busy fraction from 0 to 1 (percentage divided by 100). |
| `phone_gpu_frequency_hertz` | gauge | hertz | `/sys/class/kgsl/kgsl-3d0/gpuclk` | Current GPU clock. |
| `phone_gpu_frequency_max_hertz` | gauge | hertz | `/sys/class/kgsl/kgsl-3d0/max_gpuclk` | Maximum GPU clock. |
| `phone_battery_charge_ratio` | gauge | ratio | `/sys/class/power_supply/battery/capacity` | Battery charge from 0 to 1 (percentage divided by 100). |
| `phone_battery_voltage_volts` | gauge | volts | `/sys/class/power_supply/bms/voltage_now` | Battery voltage (microvolts divided by 1e6). |
| `phone_battery_current_amperes` | gauge | amperes | `/sys/class/power_supply/bms/current_now` | Battery current with sign flipped so positive means charging and negative means discharging. |
| `phone_battery_power_watts` | gauge | watts | Battery voltage and current | Battery power, positive while charging. |
| `phone_battery_health_ratio` | gauge | ratio | `/sys/class/power_supply/bms/charge_full` and `charge_full_design` | The gauge's estimate of health as full charge capacity divided by design capacity. |
| `phone_usb_present` | gauge | boolean | `/sys/class/power_supply/usb/present` | 1 when USB power is present, otherwise 0. |
| `phone_usb_input_watts` | gauge | watts | `/sys/class/power_supply/usb/voltage_now` and `input_current_now` | USB input power. |

## Exporter process

| Metric | Type | Unit | Source | Meaning |
| --- | --- | --- | --- | --- |
| `process_cpu_seconds_total` | counter | seconds | `getrusage(RUSAGE_SELF)` | CPU time consumed by the exporter. |
| `process_resident_memory_bytes` | gauge | bytes | `/proc/self/statm` | Resident memory of the exporter (resident pages times page size). |
| `oneplus7_exporter_build_info{version}` | gauge | info | Compile-time `VERSION` | Exporter version, value 1. |
