#!/bin/sh

# Start the optional tailnet (Tailscale) forwarder from the SD card.
# Configuration: /home/yi-hack/etc/tailnet.conf (web UI: Tailnet page).
# Binary:        /tmp/sd/yi-hack/bin/tailnetd (built by scripts/build-tailnetd.sh)
# State:         /tmp/sd/yi-hack/tailscale/tsrs_keys.json
# Log:           /tmp/sd/yi-hack/tailnetd.log

CONF_FILE="/home/yi-hack/etc/tailnet.conf"
SD_DIR="/tmp/sd/yi-hack"
BIN="$SD_DIR/bin/tailnetd"
STATE_DIR="$SD_DIR/tailscale"
LOG_FILE="$SD_DIR/tailnetd.log"
PID_FILE="/tmp/tailnetd.pid"

get_config()
{
    /home/yi-hack/bin/yi-conf get "$1" "$CONF_FILE" 2>/dev/null
}

if [ "$(get_config TAILNET_ENABLE)" != "yes" ]; then
    exit 0
fi

if [ ! -x "$BIN" ]; then
    echo "$(date) tailnetd not found at $BIN" >> "$LOG_FILE"
    exit 0
fi

# Wait for the network (Wi-Fi association can finish after system.sh starts).
wait_network()
{
    N=0
    while [ $N -lt 30 ]; do
        if ifconfig 2>/dev/null | grep -q "inet addr"; then
            return 0
        fi
        sleep 2
        N=$((N+2))
    done
    return 1
}

wait_network || true
mkdir -p "$STATE_DIR"

set -- --key-file "$STATE_DIR/tsrs_keys.json" --ports "$(get_config TAILNET_PORTS)"
AUTH_KEY=$(get_config TAILNET_AUTH_KEY)
if [ -n "$AUTH_KEY" ]; then
    set -- "$@" --auth-key "$AUTH_KEY"
fi
HOSTNAME_ARG=$(get_config TAILNET_HOSTNAME)
if [ -n "$HOSTNAME_ARG" ]; then
    set -- "$@" --hostname "$HOSTNAME_ARG"
fi

# tailnetd is built with panic=abort: a panic (tailscale-rs aborts when the
# network or the control connection disappears) ends the process, so the
# supervisor restarts it.
(
    while [ -x "$BIN" ]; do
        "$BIN" "$@" >> "$LOG_FILE" 2>&1
        sleep 10
    done
) &
echo $! > "$PID_FILE"
