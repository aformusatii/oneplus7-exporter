# oneplus7-exporter

[![CI](https://github.com/aformusatii/oneplus7-exporter/actions/workflows/ci.yml/badge.svg)](https://github.com/aformusatii/oneplus7-exporter/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A small Prometheus exporter in C for a OnePlus 7 (GM1901, SM8150) running a
Debian 12 arm64 chroot on LineageOS as a home server.

Debian's `node_exporter` 1.5.0 did not start in this chroot, and it has no
readable names for this phone's sensors. This exporter replaces it with a
single-process, single-thread program that blocks in `accept()`, reads `/proc`
and `/sys` only when scraped, does no disk writes, uses no heap in the scrape
path, and links only libc and libm. Typical figures on the phone are about
0.8 MB resident memory and 17 ms of CPU time per scrape, which is 0.11% of one
core at a 15 second interval.

It exports standard `node_*` metrics where the names fit existing dashboards,
plus `phone_*` metrics for thermals, throttling, GPU, battery and USB.

## How pull works

Prometheus pulls the exporter over the LAN. The exporter never connects out and
never writes to disk.

```text
Prometheus                         oneplus7-exporter on the phone
   |  GET /metrics HTTP/1.1                 |
   |--------------------------------------->| accept() in the single thread
   |                                        | read /proc and /sys
   |<---------------------------------------| 200 text/plain (or 404)
   |                                        | close, wait for next accept()
```

Only loopback and allowed IPv4 CIDRs are answered. The default allow list is
`192.168.100.0/24`; loopback is always allowed. If your LAN uses another range,
add `--allow <CIDR>` to the command in `deploy/oneplus7-exporter.conf`. There is
no TLS or authentication, so do not expose the port to the internet.

## Quick start

```sh
make
make test
./oneplus7-exporter --once --root tests/fixture   # print metrics once
./oneplus7-exporter &                             # serve on port 9100
curl http://127.0.0.1:9100/metrics
```

Build the production binary with `make` and run it directly, or install it under
Supervisor on the phone as described below. `make install PREFIX=/usr/local`
installs `/usr/local/sbin/oneplus7-exporter` with mode 0755 and supports
`DESTDIR` for packaging.

## Options

```text
--port N        TCP port to listen on (default 9100)
--allow CIDR    Allow IPv4 CIDR (repeatable, maximum 8; default 192.168.100.0/24)
                Loopback 127.0.0.0/8 is always allowed
--root DIR      Prefix /proc and /sys reads with DIR (also ONEPLUS7_ROOT)
--once          Collect metrics to stdout and exit
--version       Print version and exit
--help          Print usage and exit
```

Bad options, bad CIDRs, ports outside 1..65535, more than 8 `--allow` options,
unknown positional arguments and a missing `--root` directory exit with code 2.

## Install, upgrade and uninstall on the phone

Run from a checkout inside the Debian chroot on the phone, as root. The chroot
has no systemd, so the process is managed by Supervisor.

```sh
sh deploy/install.sh
```

The script builds the binary, creates the `prometheus` system user if missing,
installs `/usr/local/sbin/oneplus7-exporter` (0755) and
`/etc/supervisor/conf.d/oneplus7-exporter.conf` (0644), reloads Supervisor, and smoke-tests `http://127.0.0.1:9100/metrics`. It is
idempotent; rerun it to upgrade.

To remove the program, configuration, binary and its log:

```sh
sh deploy/uninstall.sh
```

The `prometheus` user is left in place because other exporters may use it.

## Prometheus configuration

Add the job from `deploy/prometheus-job.yml` to your Prometheus configuration,
replacing `<phone-ip>` with the phone's address:

```yaml
scrape_configs:
  - job_name: oneplus7
    static_configs:
      - targets: ["<phone-ip>:9100"]
```

## Grafana dashboard

[grafana/dashboard.json](grafana/dashboard.json) is the "OnePlus 7 Server"
dashboard as a Grafana resource. Publish it with
`gcx resources push -p grafana`, then choose your Prometheus data source at the
top of the dashboard. Its queries expect the scrape job to be named `oneplus7`.

## Metric overview

- CPU, boot time, load, memory, OOM kills, PSI pressure, disk (`sda`), network
  (`wlan0`, `docker0`), filesystem (`/data`), uname: standard `node_*` names.
- Thermal zones, cooling device throttle levels, GPU, battery and USB: `phone_*`.
- Exporter version: `oneplus7_exporter_build_info{version="..."}`.
- Exporter process CPU and resident memory: `process_*`.

See [docs/metrics.md](docs/metrics.md) for every metric with its type, unit,
source and meaning, and [docs/sample-metrics.prom](docs/sample-metrics.prom) for
real output from the phone.

## Troubleshooting

- **Connection refused from Prometheus:** check `supervisorctl status
  oneplus7-exporter`, the port in the Supervisor config, and that the process is
  listening on the phone.
- **Timeout, no response, or connection closed immediately:** the source IP is
  not allowed. Add `--allow <CIDR>` to the Supervisor command for the Prometheus
  host and restart the program. Loopback is always allowed.
- **404 Not Found:** the request path must be exactly `/metrics` (optionally
  followed by a query string starting with `?`).
- **A temperature sensor is missing:** its type must be in the sensor map in
  [docs/design.md](docs/design.md), its temperature must read between -30 and
  150 C, and the files must exist under `/sys/class/thermal`. Missing files are
  skipped.
- **Battery current sign:** the exported current is flipped so positive means
  charging and negative means discharging. `phone_battery_health_ratio` is the
  gauge's estimate from `charge_full / charge_full_design`.

## Development

```sh
make            # build oneplus7-exporter with hardening flags
make test       # fixture-based suite, offline, under 30 seconds
make lint       # cppcheck if installed, otherwise skipped
make sanitize   # build with ASan and UBSan and run the suite
make clean
```

Tests use a fixture tree under `tests/fixture` through `--root` or
`ONEPLUS7_ROOT`, so they do not depend on the host's sensors. See
[docs/design.md](docs/design.md) for design decisions and sensor mappings, and
[AGENTS.md](AGENTS.md) for maintainer notes.

## License

[MIT](LICENSE)
