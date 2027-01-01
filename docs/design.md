# Design

## Goals and constraints

The phone runs LineageOS on an Android 4.14 kernel with a Debian 12 arm64
chroot. Debian's `node_exporter` 1.5.0 did not start there, so `oneplus7-exporter` replaces it with one small C process:

- One process and one thread. The main loop blocks in `accept()`.
- No heap use in the scrape path. Output and input buffers are static.
- No disk writes. Logs go only to Supervisor's stdout log if configured.
- `/proc` and `/sys` are read only when scraped, plus a one-time scan of
  `/sys/class/thermal` at startup to map sensors.
- libc and libm only, no external runtime dependencies.
- Standard `node_*` metric and label names where they match node_exporter
  conventions; `phone_*` for sensors node_exporter does not cover.
- IPv4 only, with an explicit source address allow list.

## HTTP handling

The listener binds `0.0.0.0` and handles one connection at a time. A request is
accepted only when its first line begins with the exact bytes `GET /metrics`
followed by a space or `?`. This accepts `/metrics` and `/metrics?...`, and
returns 404 for paths such as `/`, `/metrics/`, `/metricsx`, and other methods.
A 404 sends `see /metrics\n` with `Connection: close`.

Socket receive and send calls have a 2 second timeout, so a client that connects
and sends nothing cannot block the exporter forever. After replying, the write
side is shut down and at most four non-blocking reads drain buffered request
data before close; there is no blocking drain loop.

Output is built in a fixed 64 KiB buffer. Each formatted line is written to a
small stack buffer first and appended only if the complete line fits. If the
buffer is full, the whole line is dropped; a half line is never emitted.

## Source address filtering

Loopback (`127.0.0.0/8`) is always allowed. By default
`192.168.100.0/24` is also allowed, matching the home LAN. `--allow CIDR` may be
given up to 8 times and replaces the default when present. CIDRs are parsed
strictly as IPv4 `a.b.c.d/prefix` with prefix 0..32; malformed options exit 2.
Disallowed connections are accepted and closed without reading or collecting.

## Path prefix for tests

`--root DIR` or `ONEPLUS7_ROOT=DIR` prefixes every read and directory scan under
`/proc` and `/sys` with `DIR`. Other paths, including `statvfs("/")`, are
unchanged. This lets the test suite run against `tests/fixture` without host
sensor dependencies. The root must exist and be a directory.

## Metric collection decisions

- CPU, memory, pressure, diskstats, network and filesystem metrics use
  node_exporter names and compatible units.
- Only numbered `cpuN` lines are read from `/proc/stat`. The aggregate `cpu` line
  is skipped because Prometheus can sum the cores.
- Only `sda` is exported from `/proc/diskstats`, and only `wlan0` and `docker0`
  from `/proc/net/dev`; these are the phone's relevant block and network
  devices.
- `statvfs("/")` is labelled `device="data"`, `fstype="ext4"`,
  `mountpoint="/data"` because the chroot root lives on Android's `/data`.
- `node_uname_info` uses the actual kernel `machine`, `release` and `sysname`,
  with `nodename` fixed to `oneplus7`.
- Pressure values are microseconds in `/proc/pressure/*` and are converted to
  seconds by dividing by 1e6.
- Disk sectors are converted to bytes with a fixed 512 byte sector size.
- `oneplus7_exporter_build_info{version="..."}` is compiled in from the
  `VERSION` file by the Makefile and has value 1.
- Battery current is flipped at the source: the kernel gauge reports discharge
  as positive, so the exporter negates it. Positive exported current means
  charging, negative means discharging. Battery power uses the flipped current.
- `phone_battery_health_ratio` is `charge_full / charge_full_design`; it is the
  gauge's estimate, not a calibrated capacity test.

## Thermal sensor mapping

At startup the exporter scans `/sys/class/thermal`. A `thermal_zoneN` is mapped
only when its `type` file exactly matches a known name below. Unrecognised
types, including `lvl-*` zones, are ignored. A reading is emitted only when the
`temp` file is readable, converts to a number, and lies strictly between -30 and
150 C after dividing millidegrees by 1000. This rejects bogus readings such as
`-40000` and `938019`. Missing files are skipped without failing the scrape.

Groups and sensor labels:

| Thermal zone type | `group` | `sensor` |
| --- | --- | --- |
| `cpu-0-0-usr` | `cpu` | `Core 0` |
| `cpu-0-1-usr` | `cpu` | `Core 1` |
| `cpu-0-2-usr` | `cpu` | `Core 2` |
| `cpu-0-3-usr` | `cpu` | `Core 3` |
| `cpu-1-0-usr` | `cpu` | `Core 4 A` |
| `cpu-1-1-usr` | `cpu` | `Core 5 A` |
| `cpu-1-2-usr` | `cpu` | `Core 6 A` |
| `cpu-1-3-usr` | `cpu` | `Core 7 A` |
| `cpu-1-4-usr` | `cpu` | `Core 4 B` |
| `cpu-1-5-usr` | `cpu` | `Core 5 B` |
| `cpu-1-6-usr` | `cpu` | `Core 6 B` |
| `cpu-1-7-usr` | `cpu` | `Core 7 B` |
| `cpuss-0-usr` | `cpu` | `CPU cluster 0` |
| `cpuss-1-usr` | `cpu` | `CPU cluster 1` |
| `gpuss-0-usr` | `gpu` | `GPU 0` |
| `gpuss-1-usr` | `gpu` | `GPU 1` |
| `aoss0-usr` | `soc` | `Always-on 0` |
| `aoss-1-usr` | `soc` | `Always-on 1` |
| `ddr-usr` | `soc` | `Memory` |
| `cwlan-usr` | `soc` | `Wi-Fi` |
| `video-usr` | `soc` | `Video` |
| `camera-usr` | `soc` | `Camera` |
| `cmpss-usr` | `soc` | `Compute` |
| `npu-usr` | `soc` | `NPU` |
| `q6-hvx-usr` | `soc` | `DSP` |
| `mdm-core-usr` | `soc` | `Modem core` |
| `mdm-vec-usr` | `soc` | `Modem vector` |
| `mdm-scl-usr` | `soc` | `Modem scalar` |
| `pm8150_tz` | `power` | `Power chip PM8150` |
| `pm8150b_tz` | `power` | `Charger chip PM8150B` |
| `pm8150l_tz` | `power` | `Power chip PM8150L` |
| `skin-therm` | `board` | `Skin` |
| `msm-therm` | `board` | `Board near SoC` |
| `xo-therm` | `board` | `Crystal` |
| `pa-therm1` | `board` | `Radio amplifier` |
| `battery` | `battery` | `Battery` |
| `bms` | `battery` | `Battery gauge` |

SM8150 has four little cores (0-3) and four big cores (4-7). Each big core has
two thermal sensors, hence the `A` and `B` labels mapped from `cpu-1-0-usr` up
to `cpu-1-7-usr`.

Cooling device types are mapped as follows:

| Cooling device type | `device` label |
| --- | --- |
| `thermal-cpufreq-N` | `cpuN` (index masked to 0..7) |
| `thermal-devfreq-0` | `gpu` |

Other cooling device types are ignored. `phone_throttle_level` comes from the
device's `cur_state`.

## Deployment

The chroot has no systemd, so Supervisor runs the binary as user `prometheus`.
`deploy/oneplus7-exporter.conf` is installed to
`/etc/supervisor/conf.d/oneplus7-exporter.conf` with mode 0644 and the binary to
`/usr/local/sbin/oneplus7-exporter` with mode 0755. `deploy/install.sh` is
idempotent, creates the user if missing, reloads Supervisor and smoke-tests
`/metrics`.

## Testing

The fixture tree under `tests/fixture` provides known `/proc` and `/sys`
contents, including recognised sensors, bogus zone types, out-of-range values
and one missing temperature file. `tests/test_oneplus7_exporter.py` uses only the
Python standard library and covers fixture values, missing files, 200/404
responses, slow clients, disallowed source addresses and bad arguments. The
whole suite is designed to finish well under 30 seconds.
