#!/bin/sh
# Host parity tests for yi-cgi handlers against the shell CGI scripts.
# Requires bash (the shell CGI scripts use BusyBox ash extensions such as ==).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$D/../.." && pwd)
[ -x /bin/bash ] || { echo "SKIP: bash required"; exit 0; }
T=$(mktemp -d "${TMPDIR:-/tmp}/yicgi.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/etc" "$T/bin" "$T/www/cgi-bin" "$T/script" "$T/proc"

gcc -std=gnu99 -Os -Wall -Wextra -Werror -o "$T/yi-cgi" "$D/yi-cgi.c" "$D/yi_conf.c"
gcc -std=gnu99 -Os -Wall -Wextra -Werror -o "$T/bin/yi-conf" "$D/yi-conf.c" "$D/yi_conf.c"
for f in system.conf camera.conf mqttv4.conf mqtt_advertise.conf ptz_presets.conf hostname; do
    cp "$R/src/static/static/home/yi-hack/etc/$f" "$T/etc/"
done
printf 'America/New_York\n' > "$T/etc/TZ"
cat > "$T/etc/proxychains.conf" <<'EOF'
# proxychains
strict_chain
proxy_dns
[ProxyList]
socks5 127.0.0.1 1080
socks4 10.0.0.1 1081
EOF
# No wlan0 on the test host: both sides must emit an empty address.
printf '#!/bin/sh\nexit 1\n' > "$T/bin/ifconfig"
chmod +x "$T/bin/ifconfig"
cp "$R/src/www/httpd/cgi-bin/validate.sh" "$T/www/cgi-bin/"
for s in get_configs links service; do
    sed "s|/home/yi-hack|$T|g" "$R/src/www/httpd/cgi-bin/$s.sh" > "$T/www/cgi-bin/$s.sh"
    chmod +x "$T/www/cgi-bin/$s.sh"
    cp "$T/yi-cgi" "$T/$s.sh"
done
cat > "$T/script/service.sh" <<EOF
#!/bin/sh
echo "\$@" >> "$T/svc.log"
if [ "\$2" = "status" ]; then echo stopped; fi
EOF
chmod +x "$T/script/service.sh"

fail=0
check() { # label shell_out c_out
    if diff -q "$2" "$3" >/dev/null; then
        echo "PASS: $1"
    else
        echo "FAIL: $1"
        diff "$2" "$3" | head -10 || true
        fail=1
    fi
}

# ---- get_configs.sh ----
for cs in conf=system conf=camera conf=mqtt conf=mqtt_advertise conf=ptz_presets \
          conf=proxychains "conf=system&x=1" conf=bogus "conf=sys;tem" "" \
          "conf=system'" foo=bar "conf=camera&conf=mqtt" conf=system=extra \
          x=conf=system; do
    QUERY_STRING="$cs" YI_HACK_PREFIX="$T" bash "$T/www/cgi-bin/get_configs.sh" \
        > "$T/shell.out" 2>/dev/null || true
    QUERY_STRING="$cs" YI_HACK_PREFIX="$T" "$T/get_configs.sh" \
        > "$T/c.out" 2>/dev/null || true
    check "get_configs [$cs]" "$T/shell.out" "$T/c.out"
done

# ---- links.sh ----
links_case() { # label conf_lines...
    label=$1; shift
    : > "$T/etc/system.conf"
    for kv in "$@"; do printf '%s\n' "$kv" >> "$T/etc/system.conf"; done
    PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" bash "$T/www/cgi-bin/links.sh" \
        > "$T/shell.out" 2>/dev/null || true
    PATH="$T/bin:$PATH" YI_HACK_PREFIX="$T" "$T/links.sh" \
        > "$T/c.out" 2>/dev/null || true
    check "links [$label]" "$T/shell.out" "$T/c.out"
}
links_case default RTSP=yes RTSP_STREAM=both RTSP_AUDIO=no
links_case low RTSP=yes RTSP_STREAM=low RTSP_AUDIO=pcm RTSP_PORT=8554
links_case high RTSP=yes RTSP_STREAM=high HTTPD_PORT=8080
links_case noaudio RTSP=no RTSP_STREAM=both RTSP_AUDIO=no
links_case badports RTSP=yes RTSP_STREAM=both RTSP_PORT=abc HTTPD_PORT=80
links_case missing RTSP=yes

# ---- service.sh ----
service_case() { # label query
    label=$1; query=$2
    : > "$T/svc.log"
    QUERY_STRING="$query" YI_PROC_ROOT="$T" YI_HACK_PREFIX="$T" \
        bash "$T/www/cgi-bin/service.sh" > "$T/shell.out" 2>/dev/null || true
    cp "$T/svc.log" "$T/shell.args"
    : > "$T/svc.log"
    QUERY_STRING="$query" YI_PROC_ROOT="$T" YI_HACK_PREFIX="$T" \
        "$T/service.sh" > "$T/c.out" 2>/dev/null || true
    cp "$T/svc.log" "$T/c.args"
    check "service [$label]" "$T/shell.out" "$T/c.out"
    case "$query" in
        *action=start*|*action=stop*) check "service args [$label]" "$T/shell.args" "$T/c.args" ;;
    esac
}
service_case status-rtsp 'name=rtsp&action=status'
service_case status-onvif 'name=onvif&action=status'
service_case status-wsdd 'name=wsdd&action=status'
service_case status-ftpd 'name=ftpd&action=status'
service_case status-mqtt 'name=mqtt&action=status'
service_case status-mqttcfg 'name=mqtt-config&action=status'
service_case status-mp4 'name=mp4record&action=status'
service_case status-all 'name=all&action=status'
service_case status-bogus 'name=bogus&action=status'
service_case status-none 'action=status'
service_case start-rtsp 'name=rtsp&action=start'
service_case start-rtsp-params 'name=rtsp&action=start&param1=low&param2=high'
service_case stop-onvif 'name=onvif&action=stop'
service_case start-all 'name=all&action=start'
service_case bad-char 'name=rtsp&action=status&bad=;'
service_case no-amp 'name=rtsp'
service_case five-params 'name=rtsp&action=status&extra=1&more=2&fifth=3'
service_case cut-truncate 'name=rtsp=x&action=status'

# C status handler sees a process in its /proc fixture -> started
mkdir -p "$T/proc/1234"
printf 'rRTSPServer\n' > "$T/proc/1234/comm"
printf 'rRTSPServer\0' > "$T/proc/1234/cmdline"
QUERY_STRING='name=rtsp&action=status' YI_PROC_ROOT="$T" YI_HACK_PREFIX="$T" \
    "$T/service.sh" > "$T/proc.out" 2>/dev/null || true
if grep -q '"status": "started"' "$T/proc.out"; then
    echo "PASS: service proc started"
else
    echo "FAIL: service proc started"
    cat "$T/proc.out"
    fail=1
fi

[ "$fail" -eq 0 ] || exit 1
echo "yi-cgi tests passed"
