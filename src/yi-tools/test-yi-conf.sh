#!/bin/sh
set -e
CONF=src/static/static/home/yi-hack/etc/system.conf
BIN=${YI_CONF:-/tmp/yi-conf}
fail=0
for k in RTSP RTSP_PORT MQTT TLS_BRIDGE NO_SUCH_KEY RTSP_STREAM HTTPD_PORT ONVIF_WM_SNAPSHOT; do
    a=$($BIN get "$k" "$CONF")
    b=$(grep -w "$k" "$CONF" | cut -d "=" -f2-)
    [ "$a" = "$b" ] || { echo "MISMATCH $k: [$a] vs [$b]"; fail=1; }
done
sed '/^#/d; /^$/d; s/\\/\\\\/g; s/"/\\"/g; s/\([^=]*\)=\(.*\)/"\1":"\2",/' "$CONF" > /tmp/shell.json
$BIN json "$CONF" > /tmp/c.json
diff /tmp/shell.json /tmp/c.json
[ "$fail" -eq 0 ] || exit 1
echo "yi-conf tests passed"
