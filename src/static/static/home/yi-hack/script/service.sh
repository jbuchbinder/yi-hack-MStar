#!/bin/sh
# Thin wrapper: the service control logic lives in yi-service (C).
# Usage: service.sh <name> <start|stop|status> [param1] [param2]
exec /home/yi-hack/bin/yi-service "$@"
