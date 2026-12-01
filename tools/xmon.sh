#!/bin/bash
# Send QEMU monitor commands over TCP and print the reply.
# usage: xmon.sh 'command' ['command' ...]
{
  sleep 1
  for c in "$@"; do
    printf '%s\n' "$c"
    sleep 1
  done
} | timeout 20 socat -t 4 - tcp:127.0.0.1:4444 2>/dev/null \
  | tr -d '\r' | sed 's/\x1b\[[0-9;]*[A-Za-z]//g' | grep -v '^[[:space:]]*$'
