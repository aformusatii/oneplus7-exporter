#!/bin/sh
# Run as root on the phone from a checkout of this repository.
set -eu

if [ "$(id -u)" -ne 0 ]; then
    echo "install.sh must run as root" >&2
    exit 1
fi

cd "$(dirname "$0")/.."

PREFIX=/usr/local
BIN="$PREFIX/sbin/oneplus7-exporter"
CONF_DIR=/etc/supervisor/conf.d
CONF="$CONF_DIR/oneplus7-exporter.conf"

make
make install PREFIX="$PREFIX"
chmod 0755 "$BIN"

if ! id -u prometheus >/dev/null 2>&1; then
    if command -v useradd >/dev/null 2>&1; then
        shell=/usr/sbin/nologin
        [ -x "$shell" ] || shell=/bin/false
        useradd --system --no-create-home --home-dir /var/lib/prometheus \
            --shell "$shell" prometheus
    elif command -v adduser >/dev/null 2>&1; then
        adduser --system --disabled-login --no-create-home \
            --home /var/lib/prometheus prometheus
    else
        echo "no useradd or adduser available to create prometheus" >&2
        exit 1
    fi
fi

install -d -m 0755 "$CONF_DIR"
install -m 0644 deploy/oneplus7-exporter.conf "$CONF"

if ! command -v supervisorctl >/dev/null 2>&1; then
    echo "supervisorctl not found" >&2
    exit 1
fi
supervisorctl reread
supervisorctl update
if ! supervisorctl restart oneplus7-exporter >/dev/null 2>&1; then
    supervisorctl start oneplus7-exporter
fi

smoke() {
    if command -v curl >/dev/null 2>&1; then
        curl -fsS --max-time 2 http://127.0.0.1:9100/metrics >/dev/null 2>&1
    elif command -v wget >/dev/null 2>&1; then
        wget -q -T 2 -O /dev/null http://127.0.0.1:9100/metrics >/dev/null 2>&1
    elif command -v python3 >/dev/null 2>&1; then
        python3 -c 'import urllib.request; urllib.request.urlopen("http://127.0.0.1:9100/metrics", timeout=2).read(1)' >/dev/null 2>&1
    else
        return 1
    fi
}

i=0
while [ "$i" -lt 20 ]; do
    if smoke; then
        break
    fi
    i=$((i + 1))
    sleep 0.5
done
if ! smoke; then
    echo "smoke test failed: http://127.0.0.1:9100/metrics" >&2
    exit 1
fi

echo "oneplus7-exporter installed and responding on port 9100"
