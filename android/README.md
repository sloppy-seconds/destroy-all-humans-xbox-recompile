# The game as an Android app

Two versions of one app, for arm64, Android 10 and newer, written for a Quest 3S and tried on a Quest 2:

- **flat**: the game in a window, with a gamepad. `org.sloppyseconds.dah`
- **vr**: the same with OpenXR (`DAH_XR=1` by default). `org.sloppyseconds.dah.vr`

The package name is a placeholder. The app has no game in it: the player picks their own
disc image (`.iso`/`.xiso`), which is read where it is, or copied into the app.

**To play on a headset, step by step: [`docs/quest.md`](../docs/quest.md).** This page is about the app itself.

## Build

    tools/android/apk.sh          # flat
    tools/android/apk.sh --vr     # headset
    tools/android/apk.sh --release    # unsigned; sign it yourself with apksigner

Needs podman, and `src/recomp/gen` like every build. Output, each checked by
`tools/android/check_apk.py` to hold no game data:

    android/apk/app-flat-debug.apk
    android/apk/app-vr-debug.apk
    android/apk/app-vr-release-unsigned.apk  # tools/android/apk.sh --vr --release

GitHub Actions release builds sign the APK as `android/apk/app-vr-release.apk`;
the local `--release` command above leaves it unsigned.

**Terms.** The first run builds the image, and that accepts Google's *Android Software
Development Kit License Agreement* (https://developer.android.com/studio/terms), which covers
the SDK platform, the build tools and the NDK. Read it. The app also contains SDL (zlib
licence), parts of the NDK's C++ library (Apache 2.0 with LLVM exceptions), glslang (BSD,
MIT and Apache 2.0, see its LICENSE.txt) and, in the vr version, Khronos's OpenXR loader (Apache 2.0).

## Install and run

Developer mode and USB debugging on, then:

    adb install -r android/apk/app-flat-debug.apk
    adb push your-disc.iso /sdcard/Download/
    adb logcat -s dah SDL OpenXR-Loader       # everything the game prints is under "dah"

Start it (on a Quest, look under unknown sources) and choose the image. Later starts go straight
to the game. Saves are in the app's private storage: uninstalling deletes them. The debug
version can read and write them with `adb shell run-as org.sloppyseconds.dah`.

The game's settings are environment variables. A debug build takes them from adb:

    adb shell am force-stop org.sloppyseconds.dah
    adb shell am start -n org.sloppyseconds.dah/.DiscActivity --esa dah.env DAH_INTRO=0,DAH_XR=0

For the vr version the component is `org.sloppyseconds.dah.vr/org.sloppyseconds.dah.DiscActivity`.

A crash writes the game's own report to the log and then a system one (`adb logcat -b crash`).
For symbols, `ndk-stack -sym build-android` (or `build-android-vr`). To find where time goes, use the NDK's
`simpleperf` (`app_profiler.py`), not the game's built-in profiler, which reads `/proc/self/exe`.

## Without a device

    tools/android/emulator.sh start
    tools/android/emulator.sh adb install -r /src/android/apk/app-flat-debug.apk
    tools/android/emulator.sh shot screen.png
    tools/android/emulator.sh stop

A headless x86 Android 14 that translates the app's arm64 code and draws on the CPU, at about
2 frames a second in a level. It says nothing about speed, a Quest's GPU driver, or OpenXR (it has
no runtime, so the vr version plays flat).
