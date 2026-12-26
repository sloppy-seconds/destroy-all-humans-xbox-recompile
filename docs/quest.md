# Playing on a Meta Quest

From a new headset to the game, on Linux. **Done once, on a Quest 2 (2026-12-24).** The Quest 3S this was written
for has not been tried; it is faster. Each part says what it rests on:

- **[Quest 2]** done on that headset;
- **[emulator]** done in an Android 14 emulator, which has no VR;
- **[PC]** done on the PC with a simulated headset;
- **[Meta]** from Meta's instructions, not tried;
- **[untried]** nobody has tried it.

There are two apps, and both can be installed at once:

| app | what it is | package |
|---|---|---|
| flat | the game in an ordinary window, with a gamepad | `org.sloppyseconds.dah` |
| vr | stereo 3D, head tracking, Touch controllers | `org.sloppyseconds.dah.vr` |

Neither contains the game. You need a disc image (`.iso` or `.xiso`, about 2 to 7 GB) of your own
Xbox copy, NTSC. An extracted folder does not work here.

## 1. Get `adb` on the PC

`adb` is Google's tool for talking to Android devices:

    brew install --cask android-platform-tools

It is under [Google's SDK licence](https://developer.android.com/studio/terms), and so is building
the apps. No USB rules are needed: systemd already has one for Android devices. [Quest 2]

## 2. Turn on developer mode [Meta, Quest 2]

From [Meta's device setup page](https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/).
Meta says the mode is for running, debugging and testing apps, and that other use can lead to
limits on the account.

1. On Meta's developer dashboard, create or join a developer organisation, and verify the account
   with a phone number or a payment method. You must be 18 or older.
2. In the Meta Horizon phone app: the headset icon, your headset, **Headset Settings**,
   **Developer Mode**, on.
3. Connect the headset to the PC with a USB-C **data** cable.
4. Put the headset on. When it asks about USB debugging, choose **Always allow from this computer**.
   No question? In the headset: Quick Control, the gear, **Developer**, **MTP Notification** on, and
   plug in again.

Check, on the PC:

    adb devices

The headset should be listed as `device`. `unauthorized` means step 4 is not done.

## 3. Get the apps

Built already? They are in `android/apk/`. Otherwise (needs podman and the generated code, as every
build does; details in [`android/README.md`](../android/README.md)):

    tools/android/apk.sh          # flat
    tools/android/apk.sh --vr     # vr

## 4. Install, flat app first

The flat app shows whether the game runs on this hardware at all. If it does not, neither will the
VR one, and the flat one is easier to look into.

    adb install -r android/apk/app-flat-debug.apk
    adb push your-disc.iso /sdcard/Download/

Start it from the headset's app library: the filter near the top has **Unknown Sources** for apps from outside the
store. The flat app is **DAH recomp**, the other **DAH recomp VR**. [Quest 2] Or start it from the PC:

    adb shell am start -n org.sloppyseconds.dah/.DiscActivity

On the first page press **Choose disc image…** and pick the file in Download. The choice is
remembered, and later starts go straight to the game. [emulator]

Pushing the image into the app's own folder avoids the file picker, but that copy is deleted when
the app is uninstalled. The app must be installed first: [emulator]

    adb shell mkdir -p /sdcard/Android/data/org.sloppyseconds.dah/files
    adb push your-disc.iso /sdcard/Android/data/org.sloppyseconds.dah/files/disc.iso

### What to check

- [ ] The title screen appears, and the picture looks right.
- [ ] Sound.
- [ ] A Bluetooth gamepad. The Touch controllers are only a pointer here: none of their buttons does anything in
      the game. They work in the VR app. [Quest 2]
- [ ] With a gamepad: load or start a game and stay on the farm for 5 minutes. Is it smooth, does the headset get hot?
- [ ] Go to the headset's home and come back: the game waits and goes on. [emulator]

Keep the log of that run; it has the frame rate every few seconds:

    adb logcat -d -s dah SDL OpenXR-Loader > quest-flat.log

## 5. The VR app

    adb install -r android/apk/app-vr-debug.apk

It is a separate app and asks for the disc again; the image in Download can be used by both. To push
the image instead, use the same commands with `org.sloppyseconds.dah.vr` in the path.

The disc page is a flat panel. **Play** then switches to VR. What you should see: [Quest 2]

- menus, films and cutscenes on a flat screen in front of you;
- on foot, the game around you in 3D, behind Crypto, turning with your head;
- health, ammo and radar on a screen standing in the world.

Stop if you feel sick. The game itself runs at 30 frames a second. Your head's turns are shown at
the headset's own rate.

On a Quest 2 the farm runs at about 28 of those 30, and your head's turns at 71 a second. The first time an effect
appears it can hitch for a moment. The app keeps what it learned, and from the next start on makes it ready while the title
and loading screens are up. Fine patterns in the distance still shimmer a little.

## 6. Controls in VR

| Touch | does |
|---|---|
| left stick | move; menus |
| right stick | camera; with a target locked, the next target |
| right stick click | camera behind Crypto |
| left trigger, held | lock on a target |
| right trigger | fire |
| A | jump, held: jetpack; locked on: read mind; menus: accept |
| B | locked on: second ability; menus: back |
| X | next weapon; locked on: hypnotise, or pull a held object in |
| Y | locked on: psychokinesis, throw |
| menu button | pause |
| left stick click | BACK |
| left grip + left stick | choose the thought while hypnotising |
| **both grips** | **recentre: where you look becomes ahead** |

Prompts on the screen show Xbox buttons. The full table is in [`vr-plan.md`](vr-plan.md) § Controls.

## 7. Options

There is no settings page in the headset yet. A debug build takes options from the PC, for that one
start only; starting from the library uses none of them. Close the app first, and separate options
with commas: [emulator]

    adb shell am force-stop org.sloppyseconds.dah.vr
    adb shell am start -n org.sloppyseconds.dah.vr/org.sloppyseconds.dah.DiscActivity \
        --esa dah.env DAH_VR_FIRST_PERSON=1,DAH_VR_LAYOUT=2

| option | effect |
|---|---|
| `DAH_VR_FIRST_PERSON=1` | see from Crypto's head, on foot only: the saucer and jetpack are not adapted yet |
| `DAH_VR_TURN=snap` | the right stick turns in steps; `DAH_VR_SNAP_DEG=30` sets the step (45 if not given) |
| `DAH_VR_TILT=0` | the right stick does not tilt the camera |
| `DAH_VR_PITCH_LIMIT=1` | clamp the on-foot Follow camera pitch; `DAH_VR_PITCH_MIN=-30` and `DAH_VR_PITCH_MAX=10` set the limits in degrees |
| `DAH_VR_LAYOUT=2` | right grip + A, B gives X, Y, so you can walk while using them |
| `DAH_VR_SCENES=3d` | cutscenes around you instead of on the flat screen |
| `DAH_GPU_MIP_BIAS=1.0` | softer in the distance, against shimmer (0.5 if not given). How it looks is not judged yet |
| `DAH_GPU_WARM=0` | do not make the effects ready ahead |
| `DAH_GPU_MSAA=4` | smoother edges, but on a Quest 2 four times too slow: leave it at 2 |
| `DAH_XR=0` | the VR app without VR |

## 8. Saves

Saves are inside the app. **Uninstalling deletes them.** The two apps do not share saves. These
commands need a debug build and a closed app; for the flat app, drop `.vr`. [emulator]

    P=org.sloppyseconds.dah.vr
    adb shell am force-stop $P

Copy the PC's saves to the headset. This overwrites saves of the same name there, so copy those out first:

    tar -C ~/.local/share/SloppySeconds/DestroyAllHumans/saves -c UDATA |
      adb exec-in "run-as $P sh -c 'mkdir -p files/saves && tar -x -C files/saves'"

Copy the headset's saves to a file on the PC:

    adb exec-out run-as $P tar -c -C files saves > quest-saves.tar

## 9. When something goes wrong

Clear the log, make it happen again, and save it:

    adb logcat -c
    adb logcat -s dah SDL OpenXR-Loader | tee quest.log

| what you see | what to try |
|---|---|
| `adb devices` lists nothing | another cable (many only charge), then developer mode again |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | the installed app was signed on another machine: copy the saves out, `adb uninstall <package>`, install again |
| the disc page refuses the image | it must be an Xbox image, not a zip or a folder. The game then checks that it is this game |
| the VR app stays a flat panel | look for `[XR]` in the log. `no OpenXR runtime or headset`: the headset's VR system was not found. No `[XR]` lines at all: suspect how the app is declared (`GameActivity` in `android/app/src/vr/AndroidManifest.xml`) |
| it does not start, or a message of the headset stays in front | the headset's own messages ("Finding position in room", "Customize your space") hold every app back: put it on, in a lit room, and answer them |
| black picture, or it closes at once | look for `[GPU]` lines: the graphics driver may lack something the game needs |
| it closes later | `adb logcat -d -b crash > quest-crash.log` as well. One crash in the sound code while the farm loads is known |
| you face the wrong way | hold both grips |

The headset keeps the log only for a short time: plug it in soon after something goes wrong.
A log names files and devices. Read it before posting it anywhere public.
