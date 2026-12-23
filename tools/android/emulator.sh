#!/usr/bin/env bash
# Run a command against a headless Android 14 emulator with the app on it.
#   tools/android/emulator.sh start|stop|adb <args>|shot <file.png>
# In podman (tools/android/Containerfile.emulator, built on first use), needs
# /dev/kvm. The image is x86_64 and translates the app's arm64 code: good for the
# Java side, loading the library, files and the log. It proves nothing about
# speed, a real GPU driver, or how arm64 hardware delivers faults.
# Files to give adb go in $DAH_ANDROID_CACHE (/var/tmp/dah-android), seen as /w.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
CACHE=${DAH_ANDROID_CACHE:-/var/tmp/dah-android}
NAME=dah-android-emulator
case "${1:-}" in
  start)
    podman image exists dah-android-builder ||
      podman build -t dah-android-builder -f "$PROJ/tools/android/Containerfile" "$PROJ/tools/android"
    podman image exists "$NAME" ||
      podman build -t "$NAME" -f "$PROJ/tools/android/Containerfile.emulator" "$PROJ/tools/android"
    mkdir -p "$CACHE"
    podman run -d --rm --shm-size=2g --name "$NAME" --device /dev/kvm --security-opt label=disable \
      -v "$CACHE:/w" -v "$PROJ:/src:ro" "$NAME" \
      /opt/android-sdk/emulator/emulator -avd dah -no-window -no-audio -no-boot-anim -no-snapshot -no-metrics \
        -gpu lavapipe -memory 6144 -cores 6 -partition-size 8192 >/dev/null
    podman exec "$NAME" bash -c 'adb wait-for-device; for i in $(seq 180); do
        [ "$(adb shell getprop sys.boot_completed | tr -d "\r")" = 1 ] && exit 0; sleep 1; done; exit 1'
    podman exec "$NAME" adb shell getprop ro.product.cpu.abilist ;;
  stop) podman stop -t 5 "$NAME" ;;
  adb) shift; exec podman exec -i "$NAME" adb "$@" ;;
  shot) podman exec "$NAME" adb exec-out screencap -p > "$2" ;;
  *) sed -n 2,11p "$0"; exit 2 ;;
esac
