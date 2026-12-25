#!/bin/sh
#
# yi-tls-bridge supervisor dispatcher.
#
# The bridge keeps TLS verification on both legs for the legacy cloudAPI:
#   cloudAPI --TLS (per-camera CA)--> 127.0.0.1:443 (bridge)
#   bridge   --TLS (full chain + hostname check)--> real Yi API host
#
# The supervisor state machine (enabled check, lock/failed markers, per-camera
# keys, CA bundle install, resolv.conf snapshot/restore, DNS forwarding,
# 3-strike backoff) lives in the binary's -S/-H modes; this script only
# dispatches so existing callers keep the same interface:
#
#   yi-tls-bridge.sh start           from system.sh (no-op unless enabled)
#   yi-tls-bridge.sh hint <args...>  from the cloudAPI wrapper: learns the API
#                                    host from -url and starts the supervisor
#

BIN=/home/yi-hack/bin/yi-tls-bridge

case "$1" in
    start)
        if [ -x "$BIN" ]; then
            exec "$BIN" -S
        fi
        exit 0
        ;;
    hint)
        shift
        if [ -x "$BIN" ]; then
            exec "$BIN" -H "$@"
        fi
        exit 0
        ;;
    *)
        echo "usage: $0 start | hint <cloudAPI arguments>" >&2
        exit 2
        ;;
esac
