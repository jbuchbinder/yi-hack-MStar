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
for f in system.conf camera.conf mqttv4.conf mqtt_advertise.conf ptz_presets.conf tailnet.conf hostname; do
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
for s in get_configs links service camera_settings snapshot; do
    sed "s|/home/yi-hack|$T|g" "$R/src/www/httpd/cgi-bin/$s.sh" > "$T/www/cgi-bin/$s.sh"
    chmod +x "$T/www/cgi-bin/$s.sh"
    cp "$T/yi-cgi" "$T/$s.sh"
done
cat > "$T/bin/ipc_cmd" <<EOF
#!/bin/sh
echo "\$@" >> "$T/ipc.log"
EOF
cat > "$T/bin/imggrabber" <<'EOF'
#!/bin/sh
echo "IMGG:$*"
EOF
chmod +x "$T/bin/ipc_cmd" "$T/bin/imggrabber"
printf 'y203c\n' > "$T/model_suffix"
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
          conf=proxychains conf=tailnet "conf=system&x=1" conf=bogus "conf=sys;tem" "" \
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


# ---- camera_settings.sh ----
cam_case() { # label query
    label=$1; query=$2
    : > "$T/ipc.log"
    PATH="$T/bin:$PATH" QUERY_STRING="$query" YI_HACK_PREFIX="$T" \
        bash "$T/www/cgi-bin/camera_settings.sh" > "$T/shell.out" 2>/dev/null || true
    cp "$T/ipc.log" "$T/shell.args"
    : > "$T/ipc.log"
    PATH="$T/bin:$PATH" QUERY_STRING="$query" YI_HACK_PREFIX="$T" \
        "$T/camera_settings.sh" > "$T/c.out" 2>/dev/null || true
    cp "$T/ipc.log" "$T/c.args"
    check "camera_settings [$label]" "$T/shell.out" "$T/c.out"
    check "camera_settings args [$label]" "$T/shell.args" "$T/c.args"
}
cam_case switch-off 'switch_on=no'
cam_case switch-on 'switch_on=yes'
cam_case sensitivity 'sensitivity=high'
cam_case sensitivity-bad 'sensitivity=bogus'
cam_case duplicate 'led=no&led=yes'
cam_case cruise-presets 'cruise=presets'
cam_case sound-sens 'sound_sensitivity=80'
cam_case sound-sens-bad 'sound_sensitivity=99'
cam_case unknown 'unknown=foo'
cam_case bad-char 'led=no;ir=no'
cam_case multi 'led=no&ir=no&rotate=yes'

# ---- snapshot.sh ----
img_case() { # label query
    label=$1; query=$2
    PATH="$T/bin:$PATH" QUERY_STRING="$query" YI_HACK_PREFIX="$T" \
        bash "$T/www/cgi-bin/snapshot.sh" > "$T/shell.out" 2>/dev/null || true
    PATH="$T/bin:$PATH" QUERY_STRING="$query" YI_HACK_PREFIX="$T" \
        "$T/snapshot.sh" > "$T/c.out" 2>/dev/null || true
    check "snapshot [$label]" "$T/shell.out" "$T/c.out"
}
img_case default ''
img_case low-wm 'res=low&watermark=yes'
img_case base64 'res=high&base64=yes'
img_case bad-res 'res=medium&watermark=maybe&base64=no'
img_case bad-query 'res=low&a=b;c'

# Redirect path needs /tmp/sd/record; create it only if missing and clean up.
SD_CREATED=0
if [ ! -d /tmp/sd/record ]; then
    if mkdir -p /tmp/sd/record 2>/dev/null; then SD_CREATED=1; fi
fi
if [ -d /tmp/sd/record ]; then
    for spec in "file=cap.jpg" "file=cap2.jpg&base64=yes" "file=.hidden"; do
        label="redirect $spec"
        rm -f /tmp/sd/record/cap.jpg /tmp/sd/record/cap2.jpg
        PATH="$T/bin:$PATH" QUERY_STRING="$spec" YI_HACK_PREFIX="$T" \
            bash "$T/www/cgi-bin/snapshot.sh" > "$T/shell.out" 2>/dev/null || true
        [ -f /tmp/sd/record/cap.jpg ] && cp /tmp/sd/record/cap.jpg "$T/shell.file"
        [ -f /tmp/sd/record/cap2.jpg ] && cp /tmp/sd/record/cap2.jpg "$T/shell.file"
        rm -f /tmp/sd/record/cap.jpg /tmp/sd/record/cap2.jpg
        PATH="$T/bin:$PATH" QUERY_STRING="$spec" YI_HACK_PREFIX="$T" \
            "$T/snapshot.sh" > "$T/c.out" 2>/dev/null || true
        [ -f /tmp/sd/record/cap.jpg ] && cp /tmp/sd/record/cap.jpg "$T/c.file"
        [ -f /tmp/sd/record/cap2.jpg ] && cp /tmp/sd/record/cap2.jpg "$T/c.file"
        check "snapshot [$label]" "$T/shell.out" "$T/c.out"
        if [ -f "$T/shell.file" ] || [ -f "$T/c.file" ]; then
            check "snapshot file [$label]" "$T/shell.file" "$T/c.file"
        fi
        rm -f "$T/shell.file" "$T/c.file"
    done
    rm -f /tmp/sd/record/cap.jpg /tmp/sd/record/cap2.jpg /tmp/sd/record/.hidden
    if [ "$SD_CREATED" = "1" ]; then
        rmdir /tmp/sd/record 2>/dev/null || true
        rmdir /tmp/sd 2>/dev/null || true
    fi
else
    echo "SKIP: snapshot redirect cases (/tmp/sd/record unavailable)"
fi

# ---- tailnet.sh (status CGI, C only) ----
cp "$T/yi-cgi" "$T/tailnet.sh"
mkdir -p "$T/sd/yi-hack/bin"
printf '#!/bin/sh\nexit 0\n' > "$T/sd/yi-hack/bin/tailnetd"
chmod +x "$T/sd/yi-hack/bin/tailnetd"
tailnet_status() { # label expected_grep...
    label=$1; shift
    QUERY_STRING="status=1" YI_HACK_PREFIX="$T" YI_SD_PREFIX="$T/sd" YI_PROC_ROOT="$T" \
        "$T/tailnet.sh" > "$T/tailnet.out" 2>/dev/null || true
    for pat in "$@"; do
        if grep -qF "$pat" "$T/tailnet.out"; then
            echo "PASS: tailnet [$label] $pat"
        else
            echo "FAIL: tailnet [$label] $pat"
            cat "$T/tailnet.out"
            fail=1
        fi
    done
}
tailnet_status disabled '"enabled":"no"' '"installed":"yes"' '"running":"no"'
sed -i 's/^TAILNET_ENABLE=.*/TAILNET_ENABLE=yes/' "$T/etc/tailnet.conf"
mkdir -p "$T/proc/4321"
printf 'tailnetd\n' > "$T/proc/4321/comm"
printf 'tailnetd\0--ports\0' > "$T/proc/4321/cmdline"
tailnet_status enabled '"error":"false"' '"enabled":"yes"' '"running":"yes"'
rm -f "$T/sd/yi-hack/bin/tailnetd"
tailnet_status missing-binary '"installed":"no"'
QUERY_STRING='x=;' YI_HACK_PREFIX="$T" YI_SD_PREFIX="$T/sd" YI_PROC_ROOT="$T" \
    "$T/tailnet.sh" > "$T/tailnet.out" 2>/dev/null || true
if grep -qF '"error":"true"' "$T/tailnet.out"; then
    echo "PASS: tailnet bad query"
else
    echo "FAIL: tailnet bad query"
    cat "$T/tailnet.out"
    fail=1
fi

[ "$fail" -eq 0 ] || exit 1
echo "yi-cgi tests passed"
