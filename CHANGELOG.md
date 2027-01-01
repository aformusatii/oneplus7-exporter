# Changelog

## 1.0.1 - 2027-01-01
- Fix a false CPU in `node_cpu_seconds_total`: the aggregate `cpu` line of
  `/proc/stat` was exported as a core with a changing number, which created junk
  series and skewed averages across cores. Added a regression test.
- Regenerate `docs/sample-metrics.prom` with the fixed version.
- Add a data source selector to the Grafana dashboard.
- Remove the cleanup of a pre-release `phone-exporter` from `deploy/install.sh`.
- Correct the documented unit of the load averages.
- Add the MIT license.

## 1.0.0
- Initial release of oneplus7-exporter for OnePlus 7 (SM8150) on Debian 12 arm64.
- Single-thread, accept-driven exporter with node_* and phone_* metrics.
- IPv4 allow list with --allow, --port, --root/ONEPLUS7_ROOT, --once,
  --version and --help options.
- Exact /metrics path matching, bounded HTTP timeouts and whole-line output.
- Build info metric compiled from VERSION.
- Fixture-based test suite, Supervisor deployment scripts and CI workflow.
- Grafana dashboard in `grafana/dashboard.json`.
