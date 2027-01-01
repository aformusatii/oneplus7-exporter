# Maintainer notes

- Keep the exporter as one C file, one process, one thread, blocking in
  `accept()`, with static buffers, no heap in the scrape path, no disk writes,
  and libc/libm only. Do not add dependencies.
- Do not rename metrics or labels or change their units. `docs/sample-metrics.prom`
  is real phone output: regenerate it on the phone, never edit it by hand.
- Metric changes need updates to `docs/metrics.md`, tests and fixture values.
- Bump `VERSION` and add a `CHANGELOG.md` entry for releases; the Makefile passes
  it as `-DVERSION`.
- Sensor mapping lives in `src/oneplus7-exporter.c` and is documented in
  `docs/design.md`. SM8150 big cores 4-7 each expose two thermal sensors.
- Build and verify with `make`, `make test`, `make lint`, `make sanitize`.
  Tests must stay offline and finish under 30 seconds.
- `deploy/install.sh` and `deploy/uninstall.sh` run as root on the phone.
  Supervisor is used because the chroot has no systemd.
- Do not commit personal names, e-mail addresses, tokens, serial numbers or
  hardware addresses.
