#!/bin/bash
# Regression harness for yi-watchdog against a synthetic /proc tree.
set -u
D=$(cd "$(dirname "$0")" && pwd)
WD="$D/yi-watchdog"
R="$D/root"
PASS=0; FAIL=0

mkfixture() {
  rm -rf "$R"; mkdir -p "$R/proc/net" "$R/sys/class/net/eth0" "$R/sys/class/net/wlan0" "$R/etc" "$R/script" "$R/bin"
  printf 'RTSP=yes\nRTSP_ALT=standard\nRTSP_STREAM=both\nRTSP_PORT=554\nRTSP_USE_SLOT=no\n' > "$R/etc/system.conf"
  printf 'SWITCH_ON=yes\n' > "$R/etc/camera.conf"
  cat > "$R/script/service.sh" <<EOF
#!/bin/sh
echo "\$@" >> "$R/service.log"
EOF
  chmod +x "$R/script/service.sh"
  cat > "$R/bin/wpa_cli" <<'EOF'
#!/bin/sh
echo "wpa_state=COMPLETED"
EOF
  chmod +x "$R/bin/wpa_cli"
  printf '1500\n' > "$R/sys/class/net/eth0/mtu"; printf '1500\n' > "$R/sys/class/net/wlan0/mtu"
  cat > "$R/proc/net/tcp" <<'EOF'
  sl  local_address rem_address   st tx_queue rx_queue tr tm->when retrnsmt   uid  timeout inode
   0: 00000000:022A 00000000:0000 0A 00000000:00000000 00:00000000 00000000     0        0 12345
EOF
  addproc 101 rRTSPServer 100 0
  addproc 102 h264grabber_l 200 0
  addproc 103 h264grabber_h 200 0
  addproc 104 rmm 5 0
  addproc 105 mqttv4 7 0
  : > "$R/service.log"
}
addproc() {
  local P="$R/proc/$1"; mkdir -p "$P"
  printf '%s\n' "$2" > "$P/comm"
  printf '%s\0' "$2" > "$P/cmdline"
  printf '%s (%s) S 1 1 1 0 -1 4194304 0 0 0 0 %s %s 0 0 20 0 0 0\n' "$1" "$2" "$3" "$4" > "$P/stat"
}
run1() { PATH="$R/bin:$PATH" "$WD" -c "$R/etc/system.conf" -k "$R/etc/camera.conf" -s "$R/script/service.sh" -R "$R" -d -D "$@" 2>&1; }
check() { # name expect gotfile
  if grep -q "$2" "$3"; then echo "PASS: $1"; PASS=$((PASS+1)); else echo "FAIL: $1 (missing '$2')"; FAIL=$((FAIL+1)); fi
}
nocheck() {
  if grep -q "$2" "$3"; then echo "FAIL: $1 (unexpected '$2')"; FAIL=$((FAIL+1)); else echo "PASS: $1"; PASS=$((PASS+1)); fi
}

mkfixture; o=$(mktemp)
run1 -1 -m 0 > "$o"; check "healthy: listener counted" "listen=1 established=0" "$o"; nocheck "healthy: no restart" "restarting" "$o"

mkfixture; rm -rf "$R/proc/103"
run1 -1 -m 0 > "$o"; check "missing grabber_h triggers restart" "no running processes for high res" "$o"

mkfixture; sed -i '/0A /d' "$R/proc/net/tcp"
run1 -1 -m 0 > "$o"; check "missing listener triggers restart" "listen=0" "$o"; check "missing listener restarts" "restarting rtsp" "$o"

mkfixture
printf '   1: 0100007F:022A 0100007F:C350 01 00000000:00000000 00:00000000 00000000     0        0 22222\n' >> "$R/proc/net/tcp"
PATH="$R/bin:$PATH" timeout 2 "$WD" -c "$R/etc/system.conf" -k "$R/etc/camera.conf" -s "$R/script/service.sh" -R "$R" -d -D -t 0 -m 0 > "$o" 2>&1 || true
check "lock: counter reaches limit" "10/10" "$o"; check "lock: restarts rtsp" "restarting locked" "$o"

mkfixture; rm -rf "$R/proc/104"
run1 -1 -m 0 > "$o"; check "rmm missing reboots" "check_rmm failed" "$o"

mkfixture; rm -rf "$R/proc/105"
PATH="$R/bin:$PATH" "$WD" -c "$R/etc/system.conf" -k "$R/etc/camera.conf" -s "$R/script/service.sh" -R "$R" -1 -m 0 > "$o" 2>&1
check "mqttv4 missing calls service" "mqtt start" "$R/service.log"

mkfixture
cat > "$R/bin/wpa_cli" <<'EOF'
#!/bin/sh
echo "wpa_state=DISCONNECTED"
EOF
chmod +x "$R/bin/wpa_cli"
PATH="$R/bin:$PATH" timeout 2 "$WD" -c "$R/etc/system.conf" -k "$R/etc/camera.conf" -s "$R/script/service.sh" -R "$R" -d -D -t 0 -m 0 > "$o" 2>&1 || true
check "wifi lost 6x reboots" "wifi could not be restored, rebooting" "$o"

rm -f "$o"
echo "== $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
