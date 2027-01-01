#!/usr/bin/env python3
"""Test suite for oneplus7-exporter using only the fixture tree."""

import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
FIXTURE = ROOT_DIR / "tests" / "fixture"
VERSION = (ROOT_DIR / "VERSION").read_text().strip()
BIN = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT_DIR / "oneplus7-exporter"


def check(cond, msg):
    if not cond:
        raise AssertionError(msg)


def parse_metrics(text):
    types = {}
    samples = {}
    for line in text.splitlines():
        if not line:
            continue
        if line.startswith("# TYPE "):
            name, _, typ = line[len("# TYPE "):].partition(" ")
            types[name] = typ
            continue
        if line.startswith("#"):
            continue
        metric, sep, value = line.rpartition(" ")
        check(sep == " " and metric, f"malformed metric line: {line!r}")
        samples[metric] = float(value)
    check(not text or text.endswith("\n"), "output does not end with a newline")
    return types, samples


def approx(samples, key, expected, tol=1e-6):
    check(key in samples, f"missing sample {key}")
    got = samples[key]
    limit = max(tol, abs(expected) * 1e-9)
    check(abs(got - expected) <= limit, f"{key}: got {got}, expected {expected}")


def run_once(*args, env=None):
    cmd = [str(BIN), "--once", "--root", str(FIXTURE), *args]
    return subprocess.run(cmd, capture_output=True, text=True, timeout=5, env=env)


def test_once():
    res = run_once()
    check(res.returncode == 0, f"--once failed: {res.stderr}")
    check(res.stderr == "", f"unexpected stderr: {res.stderr!r}")
    types, s = parse_metrics(res.stdout)
    hz = float(os.sysconf("SC_CLK_TCK"))

    expected_types = {
        "node_cpu_seconds_total": "counter",
        "node_boot_time_seconds": "gauge",
        "node_context_switches_total": "counter",
        "node_forks_total": "counter",
        "node_procs_running": "gauge",
        "node_procs_blocked": "gauge",
        "node_time_seconds": "gauge",
        "node_cpu_scaling_frequency_hertz": "gauge",
        "node_load1": "gauge",
        "node_load5": "gauge",
        "node_load15": "gauge",
        "node_memory_MemTotal_bytes": "gauge",
        "node_memory_MemFree_bytes": "gauge",
        "node_memory_MemAvailable_bytes": "gauge",
        "node_memory_Buffers_bytes": "gauge",
        "node_memory_Cached_bytes": "gauge",
        "node_memory_Shmem_bytes": "gauge",
        "node_memory_SReclaimable_bytes": "gauge",
        "node_memory_SwapTotal_bytes": "gauge",
        "node_memory_SwapFree_bytes": "gauge",
        "node_vmstat_oom_kill": "counter",
        "node_pressure_cpu_waiting_seconds_total": "counter",
        "node_pressure_memory_waiting_seconds_total": "counter",
        "node_pressure_memory_stalled_seconds_total": "counter",
        "node_pressure_io_waiting_seconds_total": "counter",
        "node_pressure_io_stalled_seconds_total": "counter",
        "node_disk_reads_completed_total": "counter",
        "node_disk_read_bytes_total": "counter",
        "node_disk_writes_completed_total": "counter",
        "node_disk_written_bytes_total": "counter",
        "node_disk_io_time_seconds_total": "counter",
        "node_network_receive_bytes_total": "counter",
        "node_network_receive_errs_total": "counter",
        "node_network_receive_drop_total": "counter",
        "node_network_transmit_bytes_total": "counter",
        "node_network_transmit_errs_total": "counter",
        "node_network_transmit_drop_total": "counter",
        "node_filesystem_size_bytes": "gauge",
        "node_filesystem_free_bytes": "gauge",
        "node_filesystem_avail_bytes": "gauge",
        "node_filesystem_files": "gauge",
        "node_filesystem_files_free": "gauge",
        "node_filesystem_readonly": "gauge",
        "node_uname_info": "gauge",
        "phone_temperature_celsius": "gauge",
        "phone_throttle_level": "gauge",
        "phone_gpu_busy_ratio": "gauge",
        "phone_gpu_frequency_hertz": "gauge",
        "phone_gpu_frequency_max_hertz": "gauge",
        "phone_battery_charge_ratio": "gauge",
        "phone_battery_voltage_volts": "gauge",
        "phone_battery_current_amperes": "gauge",
        "phone_battery_power_watts": "gauge",
        "phone_battery_health_ratio": "gauge",
        "phone_usb_present": "gauge",
        "phone_usb_input_watts": "gauge",
        "process_cpu_seconds_total": "counter",
        "process_resident_memory_bytes": "gauge",
        "oneplus7_exporter_build_info": "gauge",
    }
    for name, typ in expected_types.items():
        check(types.get(name) == typ, f"TYPE {name}: got {types.get(name)}, expected {typ}")

    modes = ["user", "nice", "system", "idle", "iowait", "irq", "softirq", "steal"]
    cpu0 = [1, 0, 2, 30, 0, 0, 0, 0]
    cpu1 = [2, 0, 3, 40, 0, 0, 0, 0]
    for cpu, vals in (("0", cpu0), ("1", cpu1)):
        for mode, val in zip(modes, vals):
            approx(s, f'node_cpu_seconds_total{{cpu="{cpu}",mode="{mode}"}}',
                   float(f"{val / hz:.2f}"))
    # The aggregate "cpu  ..." line must not be exported as a core.
    cpu_keys = {k for k in s if k.startswith("node_cpu_seconds_total{")}
    expected_cpu_keys = {
        f'node_cpu_seconds_total{{cpu="{cpu}",mode="{mode}"}}'
        for cpu in ("0", "1") for mode in modes
    }
    check(cpu_keys == expected_cpu_keys,
          f"unexpected CPU series: {sorted(cpu_keys ^ expected_cpu_keys)}")
    approx(s, "node_boot_time_seconds", 1700000000)
    approx(s, "node_context_switches_total", 12345)
    approx(s, "node_forks_total", 678)
    approx(s, "node_procs_running", 2)
    approx(s, "node_procs_blocked", 1)
    approx(s, "node_load1", 1.5)
    approx(s, "node_load5", 0.75)
    approx(s, "node_load15", 0.25)
    check("node_time_seconds" in s and s["node_time_seconds"] > 1700000000,
          "node_time_seconds missing or too small")

    mem = {
        "MemTotal": 1000, "MemFree": 200, "MemAvailable": 600, "Buffers": 50,
        "Cached": 300, "Shmem": 25, "SReclaimable": 10,
        "SwapTotal": 500, "SwapFree": 400,
    }
    for name, kb in mem.items():
        approx(s, f"node_memory_{name}_bytes", kb * 1024)
    approx(s, "node_vmstat_oom_kill", 7)
    approx(s, "node_pressure_cpu_waiting_seconds_total", 1.5)
    approx(s, "node_pressure_memory_waiting_seconds_total", 2.5)
    approx(s, "node_pressure_memory_stalled_seconds_total", 0.5)
    approx(s, "node_pressure_io_waiting_seconds_total", 3.5)
    approx(s, "node_pressure_io_stalled_seconds_total", 0.75)

    approx(s, 'node_disk_reads_completed_total{device="sda"}', 100)
    approx(s, 'node_disk_read_bytes_total{device="sda"}', 2000 * 512)
    approx(s, 'node_disk_writes_completed_total{device="sda"}', 50)
    approx(s, 'node_disk_written_bytes_total{device="sda"}', 1000 * 512)
    approx(s, 'node_disk_io_time_seconds_total{device="sda"}', 0.03)

    net = {
        "receive_bytes": (1000, 500), "receive_errs": (3, 0),
        "receive_drop": (4, 0), "transmit_bytes": (2000, 600),
        "transmit_errs": (11, 0), "transmit_drop": (12, 0),
    }
    for name, (wlan, docker) in net.items():
        approx(s, f'node_network_{name}_total{{device="wlan0"}}', wlan)
        approx(s, f'node_network_{name}_total{{device="docker0"}}', docker)

    for c in range(8):
        approx(s, f'node_cpu_scaling_frequency_hertz{{cpu="{c}"}}',
               [768000, 1000000, 1200000, 1400000,
                1600000, 1800000, 2000000, 2200000][c] * 1000)

    fs_keys = [
        'node_filesystem_size_bytes{device="data",fstype="ext4",mountpoint="/data"}',
        'node_filesystem_free_bytes{device="data",fstype="ext4",mountpoint="/data"}',
        'node_filesystem_avail_bytes{device="data",fstype="ext4",mountpoint="/data"}',
        'node_filesystem_files{device="data",fstype="ext4",mountpoint="/data"}',
        'node_filesystem_files_free{device="data",fstype="ext4",mountpoint="/data"}',
        'node_filesystem_readonly{device="data",fstype="ext4",mountpoint="/data"}',
    ]
    for key in fs_keys:
        check(key in s, f"missing filesystem metric {key}")
    uname_keys = [k for k in s if k.startswith("node_uname_info{")]
    check(len(uname_keys) == 1 and 'nodename="oneplus7"' in uname_keys[0],
          f"unexpected uname metric: {uname_keys}")
    approx(s, uname_keys[0], 1)

    temps = {k: v for k, v in s.items() if k.startswith("phone_temperature_celsius{")}
    expected_temps = {
        'phone_temperature_celsius{group="cpu",sensor="Core 0"}': 33.0,
        'phone_temperature_celsius{group="cpu",sensor="Core 4 A"}': 31.5,
        'phone_temperature_celsius{group="cpu",sensor="Core 4 B"}': 31.0,
        'phone_temperature_celsius{group="battery",sensor="Battery"}': 25.1,
        'phone_temperature_celsius{group="power",sensor="Power chip PM8150"}': 27.8,
    }
    check(set(temps) == set(expected_temps),
          f"unexpected temperature sensors: {sorted(temps)}")
    for key, val in expected_temps.items():
        approx(s, key, val, tol=1e-9)

    throttles = {k: v for k, v in s.items() if k.startswith("phone_throttle_level{")}
    expected_throttles = {
        'phone_throttle_level{device="cpu0"}': 0,
        'phone_throttle_level{device="cpu4"}': 2,
        'phone_throttle_level{device="gpu"}': 1,
        'phone_throttle_level{device="cpu7"}': 3,
    }
    check(set(throttles) == set(expected_throttles),
          f"unexpected cooling devices: {sorted(throttles)}")
    for key, val in expected_throttles.items():
        approx(s, key, val)

    approx(s, "phone_gpu_busy_ratio", 0.25)
    approx(s, "phone_gpu_frequency_hertz", 257000000)
    approx(s, "phone_gpu_frequency_max_hertz", 585000000)
    approx(s, "phone_battery_charge_ratio", 0.8)
    approx(s, "phone_battery_voltage_volts", 4.127919)
    approx(s, "phone_battery_current_amperes", 1.5)
    approx(s, "phone_battery_power_watts", 4.127919 * 1.5)
    approx(s, "phone_battery_health_ratio", 0.75)
    approx(s, "phone_usb_present", 1)
    approx(s, "phone_usb_input_watts", 5.0)
    approx(s, 'oneplus7_exporter_build_info{version="' + VERSION + '"}', 1)
    check("process_cpu_seconds_total" in s and s["process_cpu_seconds_total"] >= 0,
          "process_cpu_seconds_total invalid")
    approx(s, "process_resident_memory_bytes", 25 * os.sysconf("SC_PAGE_SIZE"))
    print("ok: --once fixture metrics")


def test_missing_files():
    tmp = Path(tempfile.mkdtemp(prefix=".tmp-missing-", dir=ROOT_DIR / "tests"))
    try:
        tree = tmp / "tree"
        shutil.copytree(FIXTURE, tree)
        for rel in [
            "proc/meminfo", "proc/loadavg", "proc/pressure/io",
            "sys/class/power_supply/bms/current_now",
            "sys/class/kgsl/kgsl-3d0/gpuclk",
            "sys/class/thermal/thermal_zone0/temp",
        ]:
            (tree / rel).unlink()
        shutil.rmtree(tree / "sys/devices/system/cpu/cpu3")
        env = os.environ.copy()
        env["ONEPLUS7_ROOT"] = str(tree)
        res = subprocess.run([str(BIN), "--once"], capture_output=True,
                             text=True, timeout=5, env=env)
        check(res.returncode == 0, f"missing-file run failed: {res.stderr}")
        types, s = parse_metrics(res.stdout)
        for key in s:
            check(not key.startswith("node_memory_"), "meminfo metric present despite missing file")
        check("node_load1" not in s, "load metric present despite missing file")
        check("node_pressure_io_waiting_seconds_total" not in s,
              "io pressure present despite missing file")
        check("phone_battery_current_amperes" not in s,
              "battery current present despite missing file")
        check("phone_gpu_frequency_hertz" not in s,
              "gpu frequency present despite missing file")
        check('node_cpu_scaling_frequency_hertz{cpu="3"}' not in s,
              "cpu3 frequency present despite missing directory")
        check('phone_temperature_celsius{group="cpu",sensor="Core 0"}' not in s,
              "Core 0 temperature present despite missing temp file")
        check('phone_temperature_celsius{group="cpu",sensor="Core 4 A"}' in s,
              "Core 4 A temperature lost")
        check('node_cpu_seconds_total{cpu="0",mode="user"}' in s,
              "cpu stats lost")
        approx(s, 'oneplus7_exporter_build_info{version="' + VERSION + '"}', 1)
        print("ok: missing files and ONEPLUS7_ROOT")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Server:
    def __init__(self, *args):
        self.port = free_port()
        cmd = [str(BIN), "--port", str(self.port), "--root", str(FIXTURE), *args]
        self.proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE)

    def close(self):
        if self.proc.poll() is None:
            self.proc.terminate()
            try:
                self.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.proc.kill()
                self.proc.wait(timeout=3)
        err = self.proc.stderr.read().decode(errors="replace")
        self.proc.stderr.close()
        check(not err, f"server stderr: {err}")

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()


def raw_request(port, request, host="127.0.0.1", source=None, timeout=5):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(timeout)
    try:
        if source:
            s.bind((source, 0))
        s.connect((host, port))
        s.sendall(request.encode())
        chunks = []
        while True:
            try:
                data = s.recv(65536)
            except ConnectionResetError:
                break
            if not data:
                break
            chunks.append(data)
        return b"".join(chunks)
    finally:
        s.close()


def wait_http(port, request="GET /metrics HTTP/1.1\r\nHost: localhost\r\n\r\n"):
    last = None
    for _ in range(60):
        try:
            return raw_request(port, request)
        except OSError as exc:
            last = exc
            time.sleep(0.05)
    raise AssertionError(f"server did not start: {last}")


def status_and_body(raw):
    head, sep, body = raw.partition(b"\r\n\r\n")
    check(sep, f"bad HTTP response: {raw!r}")
    status = head.split(b"\r\n", 1)[0].decode(errors="replace")
    return status, body.decode(errors="replace")


def test_http():
    with Server() as srv:
        raw = wait_http(srv.port)
        status, body = status_and_body(raw)
        check(status == "HTTP/1.1 200 OK", f"GET /metrics: {status}")
        check("oneplus7_exporter_build_info" in body and "node_cpu_seconds_total" in body,
              "200 body missing metrics")

        raw = raw_request(srv.port, "GET /metrics?x=1 HTTP/1.1\r\nHost: x\r\n\r\n")
        status, _ = status_and_body(raw)
        check(status == "HTTP/1.1 200 OK", f"GET /metrics?x=1: {status}")

        for req in [
            "GET / HTTP/1.1\r\nHost: x\r\n\r\n",
            "GET /metrics/ HTTP/1.1\r\nHost: x\r\n\r\n",
            "GET /metricsx HTTP/1.1\r\nHost: x\r\n\r\n",
            "POST /metrics HTTP/1.1\r\nHost: x\r\n\r\n",
            "GET /metric HTTP/1.1\r\nHost: x\r\n\r\n",
        ]:
            status, body = status_and_body(raw_request(srv.port, req))
            check(status == "HTTP/1.1 404 Not Found", f"{req!r}: {status}")
            check(body == "see /metrics\n", f"404 body: {body!r}")
        print("ok: HTTP 200 and 404")


def test_slow_client():
    with Server() as srv:
        wait_http(srv.port)
        slow = socket.create_connection(("127.0.0.1", srv.port), timeout=3)
        try:
            start = time.monotonic()
            raw = raw_request(srv.port, "GET /metrics HTTP/1.1\r\nHost: x\r\n\r\n")
            elapsed = time.monotonic() - start
            status, _ = status_and_body(raw)
            check(status == "HTTP/1.1 200 OK", f"request after slow client: {status}")
            check(elapsed < 5.0, f"slow client blocked server for {elapsed:.2f}s")
        finally:
            slow.close()
        print(f"ok: slow client released in {elapsed:.2f}s")


def local_nonloopback_ipv4():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))
        ip = s.getsockname()[0]
    except OSError:
        return None
    finally:
        s.close()
    return None if ip.startswith("127.") else ip


def test_disallowed_source():
    with Server("--allow", "192.0.2.0/24") as srv:
        raw = wait_http(srv.port)
        status, _ = status_and_body(raw)
        check(status == "HTTP/1.1 200 OK", f"loopback should always be allowed: {status}")

        ip = local_nonloopback_ipv4()
        if not ip:
            print("skip: disallowed source (no non-loopback IPv4 address)")
            return
        start = time.monotonic()
        raw = raw_request(srv.port, "GET /metrics HTTP/1.1\r\nHost: x\r\n\r\n",
                          host=ip, source=ip, timeout=3)
        elapsed = time.monotonic() - start
        check(b"200 OK" not in raw, f"disallowed source got a response: {raw!r}")
        check(elapsed < 1.5, f"disallowed source was not closed promptly ({elapsed:.2f}s)")
        print("ok: disallowed source rejected, loopback allowed")


def test_bad_arguments():
    bad_cases = [
        ["--port", "0"],
        ["--port", "65536"],
        ["--port", "abc"],
        ["--port"],
        ["--allow", "999.1.1.1/24"],
        ["--allow", "192.168.1.1"],
        ["--allow", "192.168.1.1/33"],
        ["--allow", "192.168.1.1/24/1"],
        ["--bogus"],
        ["9100"],
        ["--root", str(FIXTURE / "missing-root"), "--once"],
        ["--allow", "10.0.0.1/32"] * 9,
    ]
    for args in bad_cases:
        res = subprocess.run([str(BIN), *args], capture_output=True, text=True, timeout=5)
        check(res.returncode == 2,
              f"args {args}: exit {res.returncode}, stderr={res.stderr!r}")
        check(res.stderr != "", f"args {args}: no error message")

    res = subprocess.run([str(BIN), "--help"], capture_output=True, text=True, timeout=5)
    check(res.returncode == 0 and "Usage:" in res.stdout and "--allow" in res.stdout,
          "--help output wrong")
    res = subprocess.run([str(BIN), "--version"], capture_output=True, text=True, timeout=5)
    check(res.returncode == 0 and res.stdout.strip() == f"oneplus7-exporter {VERSION}",
          f"--version output wrong: {res.stdout!r}")
    res = subprocess.run(
        [str(BIN), "--once", "--root", str(FIXTURE), "--allow", "10.0.0.0/8",
         "--allow", "192.168.1.0/24"],
        capture_output=True, text=True, timeout=5)
    check(res.returncode == 0, f"valid repeated --allow failed: {res.stderr}")
    print("ok: bad arguments and help/version")


def main():
    if not BIN.exists():
        raise SystemExit(f"binary not found: {BIN}")
    test_once()
    test_missing_files()
    test_http()
    test_slow_client()
    test_disallowed_source()
    test_bad_arguments()
    print("all tests passed")


if __name__ == "__main__":
    main()
