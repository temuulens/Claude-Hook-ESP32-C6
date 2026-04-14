#!/usr/bin/env bash
CMD="$1"
PORT=$(ls /dev/cu.usbmodem* 2>/dev/null | head -n 1)
[ -z "$PORT" ] && exit 0
stty -f "$PORT" 115200 raw -echo 2>/dev/null || exit 0
printf "%s" "$CMD" > "$PORT" 2>/dev/null || true
