#!/usr/bin/env bash
# Build the VR APK inside tools/android/Containerfile (debug by default;
# VARIANT=Release builds the unsigned release APK).
# The caller supplies the Android NDK, Gradle and the container cache.
set -euo pipefail
VARIANT=${VARIANT:-Debug}
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
cd "$PROJ"

tools/android/build.sh --vr
rm -rf android/app/build  # avoid leaving an older library in the APK
(
  cd android
  gradle --no-daemon --console=plain :app:assembleVr"$VARIANT"
)

mkdir -p android/apk
for f in "$PROJ"/android/app/build/outputs/apk/vr/${VARIANT,,}/*.apk; do
  python3 "$PROJ/tools/android/check_apk.py" "$f"
  cp "$f" "$PROJ/android/apk/"
  echo "$PROJ/android/apk/$(basename "$f")"
done
