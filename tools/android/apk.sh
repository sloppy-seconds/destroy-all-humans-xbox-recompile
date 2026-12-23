#!/usr/bin/env bash
# Build the Android app in podman: the native library, then the APK.
#   tools/android/apk.sh [--vr] [--release] [--rebuild-image]
# --vr: the headset version (OpenXR) instead of the flat one.
# Output: android/apk/app-{flat,vr}-{debug,release}*.apk, checked to
# hold no game data (tools/android/check_apk.py). The debug APK is signed with a
# throwaway key and takes test settings from adb; the release one is unsigned.
#
# The first run builds the image, which accepts the Android SDK licence: see
# tools/android/Containerfile. Downloads kept between runs (Gradle's libraries,
# the debug key) go to DAH_ANDROID_CACHE, default /var/tmp/dah-android.
set -euo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
IMAGE=dah-android-builder
CACHE=${DAH_ANDROID_CACHE:-/var/tmp/dah-android}
VARIANT=Debug FLAVOUR=Flat NATIVE=
for a in "$@"; do
  case "$a" in
    --vr) FLAVOUR=Vr NATIVE=--vr ;;
    --release) VARIANT=Release ;;
    --rebuild-image) podman build --no-cache -t "$IMAGE" -f "$PROJ/tools/android/Containerfile" "$PROJ/tools/android" ;;
    *) echo "unknown: $a" >&2; exit 2 ;;
  esac
done
podman image exists "$IMAGE" ||
  podman build -t "$IMAGE" -f "$PROJ/tools/android/Containerfile" "$PROJ/tools/android"
mkdir -p "$CACHE/home"
podman run --rm --userns=keep-id --security-opt label=disable -v "$PROJ:/src" -v "$CACHE/home:/cache" -w /src \
  -e HOME=/cache -e GRADLE_USER_HOME=/cache/gradle -e ANDROID_USER_HOME=/cache/android \
  -e JOBS="${JOBS:-$(nproc)}" "$IMAGE" bash -euo pipefail -c '
    tools/android/build.sh '"$NATIVE"'
    rm -rf android/app/build      # repackaging in place leaves the old library as a gap in the file
    cd android && gradle --no-daemon --console=plain ":app:assemble'"$FLAVOUR$VARIANT"'"'
OUT=$PROJ/android/apk
mkdir -p "$OUT"
for f in "$PROJ"/android/app/build/outputs/apk/"${FLAVOUR,,}/${VARIANT,,}"/*.apk; do
  python=$PROJ/.venv/bin/python; [ -x "$python" ] || python=python3
  "$python" "$PROJ/tools/android/check_apk.py" "$f"
  cp "$f" "$OUT/"
  echo "$OUT/$(basename "$f")"
done
