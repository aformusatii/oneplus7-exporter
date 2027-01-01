/* oneplus7-exporter: minimal Prometheus exporter for the OnePlus 7.
 *
 * One process, one thread, no allocations after start, no disk writes. It blocks
 * in accept() and only reads /proc and /sys when scraped. Standard metrics use
 * node_exporter names so existing alerts and dashboards apply; phone_* covers
 * the rest. IPv4 only; loopback and configured CIDRs are answered.
 *
 * Build: make
 * Usage: oneplus7-exporter [--port N] [--allow CIDR]... [--root DIR] [--once]
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <getopt.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#ifndef VERSION
#define VERSION "dev"
#endif

static char out[65536], buf[32768];
static size_t len;
static const char *last;
static const char *root = "";
static char rootbuf[PATH_MAX];

__attribute__((format(printf, 1, 2))) static void put(const char *f, ...) {
    char line[512];
    va_list a; va_start(a, f);
    int n = vsnprintf(line, sizeof line, f, a);
    va_end(a);
    if (n > 0 && (size_t)n < sizeof line && len + (size_t)n < sizeof out) {
        memcpy(out + len, line, (size_t)n);
        len += (size_t)n;
        out[len] = 0;
    }
}
static void type(const char *name, const char *t) {
    if (!last || strcmp(last, name)) put("# TYPE %s %s\n", name, t);
    last = name;
}
static void gauge(const char *name, double v) { if (!isnan(v)) { type(name, "gauge"); put("%s %.12g\n", name, v + 0.0); } }
static void counter(const char *name, double v) { if (!isnan(v)) { type(name, "counter"); put("%s %.12g\n", name, v); } }

static const char *rootpath(char *full, size_t n, const char *path) {
    if (root[0] &&
        ((!strncmp(path, "/proc", 5) && (path[5] == '/' || path[5] == 0)) ||
         (!strncmp(path, "/sys", 4) && (path[4] == '/' || path[4] == 0)))) {
        int k = snprintf(full, n, "%s%s", root, path);
        if (k < 0 || (size_t)k >= n) return NULL;
        return full;
    }
    return path;
}

static ssize_t slurp(const char *path, char *b, size_t n) {
    char full[PATH_MAX];
    const char *p = rootpath(full, sizeof full, path);
    if (!p) { b[0] = 0; return -1; }
    int fd = open(p, O_RDONLY | O_CLOEXEC);
    size_t got = 0; ssize_t r;
    if (fd < 0) { b[0] = 0; return -1; }
    while (got < n - 1 && (r = read(fd, b + got, n - 1 - got)) > 0) got += (size_t)r;
    close(fd); b[got] = 0;
    return got ? (ssize_t)got : -1;
}
static double num(const char *path, double scale) {
    char b[64], *e;
    if (slurp(path, b, sizeof b) < 0) return NAN;
    double v = strtod(b, &e);
    return e == b ? NAN : v / scale;
}

/* ---- sensors, resolved once at start ---- */
struct zone { char path[64]; const char *group, *sensor; };
static struct zone zones[48]; static int nz;
struct cool { char path[72], dev[8]; };
static struct cool cools[16]; static int nc;

static const char *const names[][3] = {
    {"cpu-0-0-usr","cpu","Core 0"},{"cpu-0-1-usr","cpu","Core 1"},{"cpu-0-2-usr","cpu","Core 2"},{"cpu-0-3-usr","cpu","Core 3"},
    /* SM8150 has two sensors on each big core */
    {"cpu-1-0-usr","cpu","Core 4 A"},{"cpu-1-1-usr","cpu","Core 5 A"},{"cpu-1-2-usr","cpu","Core 6 A"},{"cpu-1-3-usr","cpu","Core 7 A"},
    {"cpu-1-4-usr","cpu","Core 4 B"},{"cpu-1-5-usr","cpu","Core 5 B"},{"cpu-1-6-usr","cpu","Core 6 B"},{"cpu-1-7-usr","cpu","Core 7 B"},
    {"cpuss-0-usr","cpu","CPU cluster 0"},{"cpuss-1-usr","cpu","CPU cluster 1"},
    {"gpuss-0-usr","gpu","GPU 0"},{"gpuss-1-usr","gpu","GPU 1"},
    {"aoss0-usr","soc","Always-on 0"},{"aoss-1-usr","soc","Always-on 1"},{"ddr-usr","soc","Memory"},{"cwlan-usr","soc","Wi-Fi"},
    {"video-usr","soc","Video"},{"camera-usr","soc","Camera"},{"cmpss-usr","soc","Compute"},{"npu-usr","soc","NPU"},
    {"q6-hvx-usr","soc","DSP"},{"mdm-core-usr","soc","Modem core"},{"mdm-vec-usr","soc","Modem vector"},{"mdm-scl-usr","soc","Modem scalar"},
    {"pm8150_tz","power","Power chip PM8150"},{"pm8150b_tz","power","Charger chip PM8150B"},{"pm8150l_tz","power","Power chip PM8150L"},
    {"skin-therm","board","Skin"},{"msm-therm","board","Board near SoC"},{"xo-therm","board","Crystal"},{"pa-therm1","board","Radio amplifier"},
    {"battery","battery","Battery"},{"bms","battery","Battery gauge"},
};
static void discover(void) {
    char dpath[PATH_MAX];
    const char *dp = rootpath(dpath, sizeof dpath, "/sys/class/thermal");
    DIR *d = dp ? opendir(dp) : NULL; struct dirent *e;
    char p[320], t[64]; int id;
    while (d && (e = readdir(d))) {
        snprintf(p, sizeof p, "/sys/class/thermal/%s/type", e->d_name);
        if (slurp(p, t, sizeof t) < 0) continue;
        t[strcspn(t, "\n")] = 0;
        if (sscanf(e->d_name, "thermal_zone%d", &id) == 1) {
            for (size_t i = 0; i < sizeof names / sizeof *names; i++)
                if (!strcmp(t, names[i][0]) && nz < 48) {
                    snprintf(zones[nz].path, sizeof zones[nz].path, "/sys/class/thermal/thermal_zone%d/temp", id);
                    zones[nz].group = names[i][1]; zones[nz++].sensor = names[i][2];
                }
        } else if (sscanf(e->d_name, "cooling_device%d", &id) == 1 && nc < 16) {
            int c;
            if (sscanf(t, "thermal-cpufreq-%d", &c) == 1) snprintf(cools[nc].dev, sizeof cools[nc].dev, "cpu%d", c & 7);
            else if (!strcmp(t, "thermal-devfreq-0")) strcpy(cools[nc].dev, "gpu");
            else continue;
            snprintf(cools[nc++].path, sizeof cools[0].path, "/sys/class/thermal/cooling_device%d/cur_state", id);
        }
    }
    if (d) closedir(d);
}

/* value of "key ..." at the start of a line in buf */
static double field(const char *key) {
    size_t k = strlen(key);
    for (char *l = buf; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
        if (!strncmp(l, key, k)) return strtod(l + k, NULL);
    return NAN;
}

static void collect(void) {
    static const char *const modes[] = {"user","nice","system","idle","iowait","irq","softirq","steal"};
    double hz = (double)sysconf(_SC_CLK_TCK);
    char p[96], *l, *s;
    len = 0; last = NULL; out[0] = 0;

    if (slurp("/proc/stat", buf, sizeof buf) > 0) {
        for (l = buf; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
            int cpu, off;
            /* %d skips spaces, so reject the aggregate "cpu  ..." line first */
            if (strncmp(l, "cpu", 3) || l[3] < '0' || l[3] > '9') continue;
            if (sscanf(l, "cpu%d%n", &cpu, &off) != 1) continue;
            type("node_cpu_seconds_total", "counter");
            s = l + off;
            for (int m = 0; m < 8; m++) put("node_cpu_seconds_total{cpu=\"%d\",mode=\"%s\"} %.2f\n", cpu, modes[m], (double)strtoull(s, &s, 10) / hz);
        }
        gauge("node_boot_time_seconds", field("btime "));
        counter("node_context_switches_total", field("ctxt "));
        counter("node_forks_total", field("processes "));
        gauge("node_procs_running", field("procs_running "));
        gauge("node_procs_blocked", field("procs_blocked "));
    }
    struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    gauge("node_time_seconds", (double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
    for (int c = 0; c < 8; c++) {
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", c);
        double v = num(p, 1e-3);
        if (!isnan(v)) { type("node_cpu_scaling_frequency_hertz", "gauge"); put("node_cpu_scaling_frequency_hertz{cpu=\"%d\"} %.0f\n", c, v); }
    }
    double a, b, c;
    if (slurp("/proc/loadavg", buf, sizeof buf) > 0 && sscanf(buf, "%lf %lf %lf", &a, &b, &c) == 3) {
        gauge("node_load1", a); gauge("node_load5", b); gauge("node_load15", c);
    }
    if (slurp("/proc/meminfo", buf, sizeof buf) > 0) {
        static const char *const k[][2] = {
            {"MemTotal:","node_memory_MemTotal_bytes"},{"MemFree:","node_memory_MemFree_bytes"},{"MemAvailable:","node_memory_MemAvailable_bytes"},
            {"Buffers:","node_memory_Buffers_bytes"},{"Cached:","node_memory_Cached_bytes"},{"Shmem:","node_memory_Shmem_bytes"},
            {"SReclaimable:","node_memory_SReclaimable_bytes"},{"SwapTotal:","node_memory_SwapTotal_bytes"},{"SwapFree:","node_memory_SwapFree_bytes"}};
        for (size_t i = 0; i < sizeof k / sizeof *k; i++) gauge(k[i][1], field(k[i][0]) * 1024);
    }
    if (slurp("/proc/vmstat", buf, sizeof buf) > 0) counter("node_vmstat_oom_kill", field("oom_kill "));
    static const char *const psi[][3] = {
        {"/proc/pressure/cpu","some","node_pressure_cpu_waiting_seconds_total"},{"/proc/pressure/memory","some","node_pressure_memory_waiting_seconds_total"},
        {"/proc/pressure/memory","full","node_pressure_memory_stalled_seconds_total"},{"/proc/pressure/io","some","node_pressure_io_waiting_seconds_total"},
        {"/proc/pressure/io","full","node_pressure_io_stalled_seconds_total"}};
    for (size_t i = 0; i < sizeof psi / sizeof *psi; i++)
        if (slurp(psi[i][0], buf, sizeof buf) > 0 && (l = strstr(buf, psi[i][1])) && (s = strstr(l, "total="))) counter(psi[i][2], strtod(s + 6, NULL) / 1e6);

    if (slurp("/proc/diskstats", buf, sizeof buf) > 0 && (l = strstr(buf, " sda "))) {
        unsigned long long r, rs, w, ws, io;
        if (sscanf(l, " sda %llu %*u %llu %*u %llu %*u %llu %*u %*u %llu", &r, &rs, &w, &ws, &io) == 5) {
            const char *const n[] = {"node_disk_reads_completed_total","node_disk_read_bytes_total","node_disk_writes_completed_total","node_disk_written_bytes_total","node_disk_io_time_seconds_total"};
            double v[] = {(double)r, (double)rs * 512, (double)w, (double)ws * 512, (double)io / 1000};
            for (int i = 0; i < 5; i++) { type(n[i], "counter"); put("%s{device=\"sda\"} %.12g\n", n[i], v[i]); }
        }
    }
    if (slurp("/proc/net/dev", buf, sizeof buf) > 0) {
        static const char *const dev[] = {"wlan0", "docker0"};
        static const char *const n[] = {"node_network_receive_bytes_total","node_network_receive_errs_total","node_network_receive_drop_total",
                                        "node_network_transmit_bytes_total","node_network_transmit_errs_total","node_network_transmit_drop_total"};
        static const int col[] = {0, 2, 3, 8, 10, 11};
        unsigned long long v[2][16]; int have[2] = {0, 0};
        for (int d = 0; d < 2; d++) {
            snprintf(p, sizeof p, "%s:", dev[d]);
            if (!(l = strstr(buf, p))) continue;
            s = l + strlen(p); have[d] = 1;
            for (int i = 0; i < 16; i++) v[d][i] = strtoull(s, &s, 10);
        }
        for (int i = 0; i < 6; i++) for (int d = 0; d < 2; d++) if (have[d]) { type(n[i], "counter"); put("%s{device=\"%s\"} %llu\n", n[i], dev[d], v[d][col[i]]); }
    }
    struct statvfs f; /* the chroot's root directory lives on Android's /data */
    if (!statvfs("/", &f)) {
        const char *const n[] = {"node_filesystem_size_bytes","node_filesystem_free_bytes","node_filesystem_avail_bytes","node_filesystem_files","node_filesystem_files_free","node_filesystem_readonly"};
        double u = (double)f.f_frsize, v[] = {(double)f.f_blocks * u, (double)f.f_bfree * u, (double)f.f_bavail * u, (double)f.f_files, (double)f.f_ffree, (f.f_flag & ST_RDONLY) ? 1 : 0};
        for (int i = 0; i < 6; i++) { type(n[i], "gauge"); put("%s{device=\"data\",fstype=\"ext4\",mountpoint=\"/data\"} %.15g\n", n[i], v[i]); }
    }
    struct utsname un;
    if (!uname(&un)) { type("node_uname_info", "gauge"); put("node_uname_info{machine=\"%s\",nodename=\"oneplus7\",release=\"%s\",sysname=\"%s\"} 1\n", un.machine, un.release, un.sysname); }

    for (int i = 0; i < nz; i++) {
        double t = num(zones[i].path, 1000);
        if (t > -30 && t < 150) { type("phone_temperature_celsius", "gauge"); put("phone_temperature_celsius{group=\"%s\",sensor=\"%s\"} %.1f\n", zones[i].group, zones[i].sensor, t); }
    }
    for (int i = 0; i < nc; i++) {
        double v = num(cools[i].path, 1);
        if (!isnan(v)) { type("phone_throttle_level", "gauge"); put("phone_throttle_level{device=\"%s\"} %.0f\n", cools[i].dev, v); }
    }
#define G "/sys/class/kgsl/kgsl-3d0/"
#define B "/sys/class/power_supply/"
    gauge("phone_gpu_busy_ratio", num(G "gpu_busy_percentage", 100));
    gauge("phone_gpu_frequency_hertz", num(G "gpuclk", 1));
    gauge("phone_gpu_frequency_max_hertz", num(G "max_gpuclk", 1));
    gauge("phone_battery_charge_ratio", num(B "battery/capacity", 100));
    double v = num(B "bms/voltage_now", 1e6), i = -num(B "bms/current_now", 1e6); /* gauge reports discharge as positive */
    gauge("phone_battery_voltage_volts", v);
    gauge("phone_battery_current_amperes", i);
    gauge("phone_battery_power_watts", v * i);
    gauge("phone_battery_health_ratio", num(B "bms/charge_full", 1) / num(B "bms/charge_full_design", 1));
    gauge("phone_usb_present", num(B "usb/present", 1));
    gauge("phone_usb_input_watts", num(B "usb/voltage_now", 1e6) * num(B "usb/input_current_now", 1e6));

    type("oneplus7_exporter_build_info", "gauge");
    put("oneplus7_exporter_build_info{version=\"%s\"} 1\n", VERSION);
    struct rusage ru; getrusage(RUSAGE_SELF, &ru);
    counter("process_cpu_seconds_total", (double)(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) + (double)(ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1e6);
    if (slurp("/proc/self/statm", buf, sizeof buf) > 0 && sscanf(buf, "%*u %lf", &a) == 1) gauge("process_resident_memory_bytes", a * (double)sysconf(_SC_PAGESIZE));
}

static void reply(int c, const char *status, const char *body, size_t n) {
    char h[160];
    int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: text/plain; version=0.0.4\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", status, n);
    if (send(c, h, (size_t)k, MSG_NOSIGNAL | MSG_MORE) < 0) return;
    while (n) { ssize_t w = send(c, body, n, MSG_NOSIGNAL); if (w <= 0) return; body += w; n -= (size_t)w; }
}

static int parse_port(const char *s) {
    long v = 0;
    if (!s || !*s) return -1;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return -1;
        v = v * 10 + (*p - '0');
        if (v > 65535) return -1;
    }
    return (v >= 1 && v <= 65535) ? (int)v : -1;
}

static int parse_ipv4(const char *s, const char *end, uint32_t *out) {
    uint32_t v = 0;
    const char *p = s;
    for (int part = 0; part < 4; part++) {
        if (p >= end || *p < '0' || *p > '9') return 0;
        unsigned n = 0; int digits = 0;
        while (p < end && *p >= '0' && *p <= '9') {
            n = n * 10 + (unsigned)(*p - '0');
            if (++digits > 3 || n > 255) return 0;
            p++;
        }
        v = (v << 8) | n;
        if (part < 3) {
            if (p >= end || *p != '.') return 0;
            p++;
        }
    }
    if (p != end) return 0;
    *out = v;
    return 1;
}

static int parse_cidr(const char *s, uint32_t *net, uint32_t *mask) {
    const char *slash = strchr(s, '/');
    uint32_t ip, m = 0;
    if (!slash || strchr(slash + 1, '/') || !parse_ipv4(s, slash, &ip)) return 0;
    const char *p = slash + 1;
    if (!*p) return 0;
    unsigned prefix = 0; int digits = 0;
    while (*p) {
        if (*p < '0' || *p > '9') return 0;
        prefix = prefix * 10 + (unsigned)(*p - '0');
        if (++digits > 2 || prefix > 32) return 0;
        p++;
    }
    for (unsigned i = 0; i < prefix; i++) m |= 1u << (31 - i);
    *mask = m;
    *net = ip & m;
    return 1;
}

static int set_root(const char *s) {
    size_t n = strlen(s);
    if (!n || n >= sizeof rootbuf) return 0;
    memcpy(rootbuf, s, n + 1);
    while (n > 1 && rootbuf[n - 1] == '/') rootbuf[--n] = 0;
    struct stat st;
    if (stat(rootbuf, &st) || !S_ISDIR(st.st_mode)) return 0;
    if (!strcmp(rootbuf, "/")) rootbuf[0] = 0;
    root = rootbuf;
    return 1;
}

static void usage(FILE *f) {
    fprintf(f,
        "Usage: oneplus7-exporter [OPTIONS]\n"
        "\n"
        "Minimal Prometheus exporter for the OnePlus 7 (SM8150).\n"
        "\n"
        "Options:\n"
        "  --port N        TCP port to listen on (default 9100)\n"
        "  --allow CIDR    Allow IPv4 CIDR (repeatable, max 8; default 192.168.100.0/24);\n"
        "                  loopback is always allowed\n"
        "  --root DIR      Prefix /proc and /sys reads with DIR\n"
        "  --once          Collect and print metrics, then exit\n"
        "  --version       Print version and exit\n"
        "  --help          Show this help and exit\n"
        "\n"
        "Environment: ONEPLUS7_ROOT sets the same prefix as --root.\n");
}

int main(int argc, char **argv) {
    int port = 9100, once = 0, nallow = 0, root_given = 0;
    struct { uint32_t net, mask; } allow[8];
    const char *rootopt = getenv("ONEPLUS7_ROOT");
    static const struct option longopts[] = {
        {"port", required_argument, NULL, 'p'},
        {"allow", required_argument, NULL, 'a'},
        {"root", required_argument, NULL, 'r'},
        {"once", no_argument, NULL, 'o'},
        {"version", no_argument, NULL, 'v'},
        {"help", no_argument, NULL, 'h'},
        {NULL, 0, NULL, 0}
    };
    opterr = 0;
    int opt;
    while ((opt = getopt_long(argc, argv, "", longopts, NULL)) != -1) {
        switch (opt) {
        case 'p': {
            int v = parse_port(optarg);
            if (v < 0) { fprintf(stderr, "oneplus7-exporter: invalid port: %s\n", optarg); return 2; }
            port = v;
            break;
        }
        case 'a':
            if (nallow >= 8) { fprintf(stderr, "oneplus7-exporter: too many --allow options (max 8)\n"); return 2; }
            if (!parse_cidr(optarg, &allow[nallow].net, &allow[nallow].mask)) {
                fprintf(stderr, "oneplus7-exporter: invalid CIDR: %s\n", optarg);
                return 2;
            }
            nallow++;
            break;
        case 'r': rootopt = optarg; root_given = 1; break;
        case 'o': once = 1; break;
        case 'v': printf("oneplus7-exporter %s\n", VERSION); return 0;
        case 'h': usage(stdout); return 0;
        default:
            fprintf(stderr, "oneplus7-exporter: invalid option\nTry 'oneplus7-exporter --help'.\n");
            return 2;
        }
    }
    if (optind != argc) {
        fprintf(stderr, "oneplus7-exporter: unexpected argument: %s\n", argv[optind]);
        return 2;
    }
    if (rootopt && (root_given || *rootopt)) {
        if (!*rootopt || !set_root(rootopt)) {
            fprintf(stderr, "oneplus7-exporter: invalid root directory: %s\n", rootopt);
            return 2;
        }
    }
    if (!nallow) {
        parse_cidr("192.168.100.0/24", &allow[0].net, &allow[0].mask);
        nallow = 1;
    }
    discover();
    if (once) { collect(); fwrite(out, 1, len, stdout); return 0; }
    int one = 1;
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) { perror("socket"); return 1; }
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 8)) { perror("listen"); return 1; }
    for (;;) {
        struct sockaddr_in peer; socklen_t pl = sizeof peer;
        int c = accept4(s, (struct sockaddr *)&peer, &pl, SOCK_CLOEXEC);
        if (c < 0) { usleep(100000); continue; }
        uint32_t ip = ntohl(peer.sin_addr.s_addr);
        int ok = (ip >> 24) == 127;
        for (int i = 0; i < nallow && !ok; i++)
            if ((ip & allow[i].mask) == allow[i].net) ok = 1;
        if (ok) {
            struct timeval tv = {.tv_sec = 2};
            char rq[1024];
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
            ssize_t n = recv(c, rq, sizeof rq - 1, 0);
            if (n > 0) {
                rq[n] = 0;
                if (!strncmp(rq, "GET /metrics", 12) && (rq[12] == ' ' || rq[12] == '?')) {
                    collect();
                    reply(c, "200 OK", out, len);
                } else reply(c, "404 Not Found", "see /metrics\n", 13);
                shutdown(c, SHUT_WR);
                for (int i = 0; i < 4 && recv(c, rq, sizeof rq, MSG_DONTWAIT) > 0; i++) ;
            }
        }
        close(c);
    }
}
