#!/bin/sh
# Run as root on the phone to remove oneplus7-exporter.
set -eu

if [ "$(id -u)" -ne 0 ]; then
    echo "uninstall.sh must run as root" >&2
    exit 1
fi

PREFIX=/usr/local
BIN="$PREFIX/sbin/oneplus7-exporter"
CONF=/etc/supervisor/conf.d/oneplus7-exporter.conf

if command -v supervisorctl >/dev/null 2>&1; then
    supervisorctl stop oneplus7-exporter >/dev/null 2>&1 || true
fi
rm -f "$CONF"
if command -v supervisorctl >/dev/null 2>&1; then
    supervisorctl reread >/dev/null 2>&1 || true
    supervisorctl update >/dev/null 2>&1 || true
fi
rm -f "$BIN"
rm -f /var/log/supervisor/oneplus7-exporter.log*
echo "oneplus7-exporter removed"
