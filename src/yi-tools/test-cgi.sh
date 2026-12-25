#!/bin/sh
# Host parity tests for yi-cgi handlers against the shell CGI scripts.
# Requires bash (the shell CGI scripts use BusyBox ash extensions such as ==).
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$(cd "$D/../.." && pwd)
[ -x /bin/bash ] || { echo "SKIP: bash required"; exit 0; }
T=$(mktemp -d "${TMPDIR:-/tmp}/yicgi.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/etc" "$T/www/cgi-bin"

gcc -std=gnu99 -Os -Wall -Wextra -Werror -o "$T/yi-cgi" "$D/yi-cgi.c" "$D/yi_conf.c"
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
cp "$R/src/www/httpd/cgi-bin/validate.sh" "$T/www/cgi-bin/"
sed "s|/home/yi-hack|$T|g" "$R/src/www/httpd/cgi-bin/get_configs.sh" > "$T/www/cgi-bin/get_configs.sh"
chmod +x "$T/www/cgi-bin/get_configs.sh"
cp "$T/yi-cgi" "$T/get_configs.sh"

fail=0
for cs in conf=system conf=camera conf=mqtt conf=mqtt_advertise conf=ptz_presets \
          conf=proxychains "conf=system&x=1" conf=bogus "conf=sys;tem" "" \
          "conf=system'" foo=bar "conf=camera&conf=mqtt" conf=system=extra \
          x=conf=system; do
    QUERY_STRING="$cs" YI_HACK_PREFIX="$T" bash "$T/www/cgi-bin/get_configs.sh" \
        > "$T/shell.out" 2>/dev/null || true
    QUERY_STRING="$cs" YI_HACK_PREFIX="$T" "$T/get_configs.sh" \
        > "$T/c.out" 2>/dev/null || true
    if diff -q "$T/shell.out" "$T/c.out" >/dev/null; then
        echo "PASS: get_configs [$cs]"
    else
        echo "FAIL: get_configs [$cs]"
        diff "$T/shell.out" "$T/c.out" | head -10 || true
        fail=1
    fi
done
[ "$fail" -eq 0 ] || exit 1
echo "yi-cgi tests passed"
