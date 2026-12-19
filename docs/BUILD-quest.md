# Meta Quest base APK

The `android/` project is the first Android/Quest porting layer. It produces an
ARM64 APK that is recognized as an immersive Quest application, enters through
Android's native lifecycle, initializes the Khronos Android OpenXR loader,
creates an OpenXR instance, requests an HMD system, lets OpenXR create the
required Vulkan instance/device, and creates an XR session. It is an integration
build, not yet a playable Skyward Sword build: it currently stays on the
headset loading screen and writes bootstrap/lifecycle messages to logcat.

This layout follows the working standalone approach used by Shipwright-VR:
an ARM64-only Android package, Quest manifest metadata, a native activity, and
the Khronos OpenXR loader packaged through Gradle Prefab.

## Requirements

- JDK 17 or newer
- Android SDK Platform 36 and Build Tools 35.0.0 or newer
- Android NDK `27.1.12297006`
- CMake 3.31.6
- Android Studio, or the included Gradle 8.11.1 wrapper

Set `ANDROID_HOME` to the SDK directory, then build from the repository root:

```powershell
cd android
.\gradlew.bat assembleDebug
```

The debug-signed APK is written below
`android/app/build/outputs/apk/debug/`. Install it with:

```powershell
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb logcat -s SkyRecompQuest
```

Tags matching `quest-smoketest-v*` run the Quest workflow, verify the release
APK, retain it as an Actions artifact, and publish it as a GitHub pre-release.
See [the smoke-test procedure](QUEST-SMOKETEST.md) before distributing one.

## Personal game-data build (work in progress)

`tools/quest/build-personal-apk.ps1` accepts the player's existing extracted
game directory (`exefs/` plus `romfs/`). It generates AArch64 code, builds the
private `libskygame.so`, and packages it only into a local `personalRelease`
APK. With `-Install`, it also installs the APK and copies the extracted data to
the app-specific Quest directory through ADB. Generated code and game data are
ignored by Git and must never be uploaded to a release.

The `personal` APK carries the game runtime itself: `android/engine` builds
`runtime/` as `libmain.so` (SDL3's Android activity, the Vulkan renderer, the
OpenXR code of the PC VR build) and `libskygame.so` is linked against it. The
`publicRuntime` flavor is still the smoke test. State of the personal build:

- This branch has reached the opening movie and the following scene on
  Quest 3 using the system Adreno driver and an optional FFmpeg build.
  Full-game stability, sustained frame rates and physical controller input
  still need testing.
- It needs Vulkan 1.3 and Android 14 (`minSdk 34`): Quest 3 / 3S.
- The game's fixed address range (`0x7000000000`-`0x7320000000`) must be free
  in the app process; if it is not, logcat (`adb logcat -s SkyRecomp`) lists
  what is in the way.
- To enable the video decoder, configure FFmpeg as described below. Leaving
  it out can cause a crash when a movie starts.
- The first native build downloads SDL3, shaderc and VMA sources.

Windows players download and run the single `Skyrecomp-VR APK Builder.exe`.
The application embeds and privately extracts its build payload automatically.
Its GUI only asks for the extracted game folder; on the first build it offers
to download Microsoft OpenJDK 21 and the official Android command-line tools,
then installs the pinned Platform, Build Tools, NDK, CMake, and ADB packages.
The player does not need to configure Java or Android SDK paths; Python 3
must be installed, because the code generator runs on it. The
**Remove installed tools** button deletes only that private toolchain; it does
not touch extracted game data or built APKs.
The PowerShell script remains the internal build
backend so the same operation can be automated and diagnosed from its log.

Linux players (x86-64) download `Skyrecomp-VR-APK-Builder-x86_64.AppImage`,
make it executable and run it. It is the same builder with the same steps
(`tools/quest/gui-linux`, scripts in `tools/quest/linux/`); it keeps its
sources, private tools and the built APK in
`~/.local/share/skyrecomp-vr-apk-builder/`. It needs `bash`, `curl`, `tar` and
`python3`, and for the USB install the usual Android udev rules.
`tools/quest/build-appimage.sh` builds it (needs the .NET 8 SDK).

Maintainers can create the standalone executable with
`tools/quest/build-packager.ps1`. Tags matching `quest-packager-v*` compile and
self-test the real Windows executable before attaching the standalone EXE to a GitHub
pre-release.

The finished APK is placed in
`android/app/build/outputs/apk/personal/release/` (under
`%LOCALAPPDATA%\Skyrecomp-VR APK Builder\payload\<version>\` when built
with the GUI; **Open output folder** goes there). It contains generated code
derived from that player's game executable, so it is a personal artifact and
must not be uploaded or shared.

## Quest 3 compatibility build

For a personal source build, set `SKYRECOMP_FFMPEG_DIR` to an absolute
path **outside the checkout** before running Gradle. CMake also accepts
`-DSKYRECOMP_FFMPEG_DIR=<prefix>`. This directory needs headers under
`include/` and static Android arm64 archives for avformat, avcodec,
swscale and avutil under `lib/`. A clean build without the variable uses
the existing movie stub. The public smoke test remains independent of FFmpeg.

The tested configuration uses FFmpeg 7.1.1 with an Android API 34 compiler,
position-independent code, the Matroska demuxer and VP9 and Vorbis decoders.
For example, from a separate FFmpeg source directory on x86-64 Linux,
with `ANDROID_NDK_HOME` pointing at the NDK and the prefix set as above,

```sh
: "${ANDROID_NDK_HOME:?}" "${SKYRECOMP_FFMPEG_DIR:?}"
toolchain="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
./configure --prefix="$SKYRECOMP_FFMPEG_DIR" --target-os=android --arch=aarch64 \
    --cc="$toolchain/aarch64-linux-android34-clang" --ar="$toolchain/llvm-ar" \
    --nm="$toolchain/llvm-nm" --ranlib="$toolchain/llvm-ranlib" --strip="$toolchain/llvm-strip" \
    --enable-cross-compile --enable-static --enable-pic --disable-shared --disable-autodetect \
    --disable-programs --disable-doc --disable-debug --disable-network --disable-everything \
    --disable-avdevice --disable-avfilter --disable-postproc --disable-swresample \
    --enable-avformat --enable-avcodec --enable-avutil --enable-swscale --enable-pthreads \
    --enable-demuxer=matroska --enable-decoder=vp9,vorbis --enable-parser=vp9,vorbis --enable-protocol=file
make -j4
make install
```

Use a matching, privately prepared `exefs/` directory and `romfs.bin` in the
app's `files/extracted/` directory. The existing installer copies a loose
`romfs/` folder. Check that `romfs.bin` is also present because the runtime
opens that image for storage. Keep both the data and personal APK local.

### On-device checks

1. Launch while wearing the headset. Confirm OpenXR reports a stereo
   swapchain and a focused session. Check both eyes and controller tracking.
2. Check audio and video through the end of the opening movie. Test
   standby and resume separately. Audio is expected to pause in standby.
3. With desktop mirroring off, hold the left stick button to open settings
   and use Back to close them. Check the keyboard during name entry.
4. Check frame pacing in gameplay. Movie frame rates do not predict the
   cost of rendering a 3D scene. Test saves, maps, inventory and the ending.

### Vulkan driver and texture diagnostics

Check the app log for the GPU, driver name and version, Vulkan 1.3 features
and the OpenXR stereo swapchain. The Quest VR path uses SDL for events and
renders the menu offscreen. It does not allocate a second swapchain for
the Android window. The desktop path still uses a window swapchain.

To query the system driver independently, from this checkout on a Linux
x86-64 host with the Android NDK and one connected Quest in developer mode,
run the following commands. The temporary test folder contains only the
probe executable.

```sh
(
    set -eu
    toolchain="${ANDROID_NDK_HOME:?}/toolchains/llvm/prebuilt/linux-x86_64/bin"
    local_dir=$(mktemp -d)
    trap 'rm -f "$local_dir/probe" && rmdir "$local_dir"' EXIT
    "$toolchain/aarch64-linux-android34-clang" -O2 tools/test_quest_formats.c -lvulkan -o "$local_dir/probe"
    remote_dir=$(adb shell mktemp -d /data/local/tmp/quest-formats-XXXXXX | tr -d '\r')
    case "$remote_dir" in /data/local/tmp/quest-formats-??????) ;; *) exit 1 ;; esac
    adb push "$local_dir/probe" "$remote_dir/probe"
    result=0
    adb shell "chmod 700 $remote_dir/probe && $remote_dir/probe" || result=$?
    adb shell "rm -f $remote_dir/probe && rmdir $remote_dir"
    exit "$result"
)
```

Compare the version in the probe with the app log. A per-app driver can
differ from the system driver. On the tested Quest 3, both reported
Adreno 740 driver `0x80345009` with Vulkan 1.3.295. All 102 combinations
of image format and usage were available. These are capability queries
for BC, ASTC LDR, common color and depth formats. They do not test actual
texel values or guarantee that every scene is rendered correctly.

### Frame pacing

Quest defaults to the existing adaptive resolution mode, with a 0.70
floor and a 1.00 ceiling. Saved VR settings take precedence. To keep a
fixed scale, set `dynamic_resolution = false` in the `[VR]` section of
`skyrecomp.ini`. The desktop defaults are unchanged.

In a short Quest 3 comparison after the opening movie, the same 3D
sequence ran at about 27 FPS at 1.00 and 32 FPS after scaling down to
0.70. Both were below the 72 Hz display rate. These are steady intervals
from a single run, excluding standby, transitions and wake-up. The
trade-off is lower sharpness under load. Movie rates are not 3D rates.

### Quest rendering cost

On Quest the in-eye HUD uses its source texture directly. A separate
OpenXR HUD swapchain is still available with `SKYRECOMP_VR_PANEL_QUAD=1`.
The projected bounds of each panel limit which tiles the overlay pass
touches. The full eye viewport and texture coordinates stay unchanged.
A panel crossing the eye plane falls back to the full render area.

The eye transfer keeps the clean world image for menus before drawing
the vignette or HUD. With a UNORM source and an sRGB swapchain, the
staging image already contains the required bytes. A non-world frame
that reuses this image first preserves that scene. The Android renderer
can also clear an entire attachment at the start of a pass. Partial
clears and clears inside a pass retain their original draw order.
Set `SKYRECOMP_NO_TILE_CLEAR=1` to compare the original clear path.

The Android stereo path lists UNORM and sRGB views for single-level,
single-sample RGBA8/BGRA8 eye and HUD images. The driver can plan the
image layout around those views. Allocation retries without the list
if needed. Set `LARECOMP_VK_FORMAT_LIST=0` for the unrestricted path.
The broader `=1` diagnostic also affects other color textures.

When the eyes share an unmodified vertex stream, the second replay can
reuse the first upload even in a list with depth targets. The original
per-command, address, size and lifetime checks still apply. Depth and
shadow uniforms are uploaded independently. `SKYRECOMP_VR_NO_EYE_MEMO=1`
disables the existing reuse table for comparison.

In a short Quest 3 test at 72 Hz with fixed 1680×1760 eyes, 4× anisotropic
filtering, no foveation and the watercolor filter off, the first-person
view after the opening camera move averaged 33.1 FPS before these
changes and 60.3 FPS afterwards. Median GPU time was 29.4 and 15.8 ms
respectively. The 95th percentile frame interval fell from 35.9 to
18.2 ms. Both exceed the 13.9 ms budget for 72 FPS. These diagnostics
sampled the same stationary view at roughly 800 draws and 59 passes
per frame. They do not predict the frame rate across the whole game.

### Quest replay cost and stereo options

During Android VR playback, graphics draws bypass the descriptor set
cache. Around seven of 1,600 sets per frame were reused in the scene
above. A different uniform buffer offset already makes a different key.
Compute retains the cache. The fragment identifier now lives with the
translated program. Vertex and index uploads still use the original
restart rules, with a maximum-index reduction that can run in parallel
on ARM64.

Keep separate eye passes for normal play. With
`SKYRECOMP_VR_MULTIVIEW=1`, the Android shader rewriter specializes the
two eye bodies to use constant descriptor indices. This avoids a severe
slowdown on the tested Adreno driver, but the first-person scene still
averaged about 50 FPS. This option also takes more time to compile shaders
on first use.

In a separate test, going from 1.00 to 0.97 or 0.90 activated the FSR
upscaler. Those two samples averaged 47.3 and 47.8 FPS. Returning to 1.00
restored 60.6 FPS. This build leaves the resolution, filtering and
foveation choices unchanged.

Run the index scan and shader rewrite checks from the repository root.

```sh
clang -std=c11 -O2 -Iruntime/nvn/vulkan tools/test_index_bounds.c -o /tmp/test_index_bounds
/tmp/test_index_bounds
clang -std=c11 -D__ANDROID__ -Iruntime/nvn/vulkan tools/test_multiview_static.c runtime/nvn/vulkan/multiview.c -o /tmp/test_mv_static
/tmp/test_mv_static
```

To compare builds, use the same save and camera, leave both controllers
in the same position, and separate loading, standby and wake-up from
active gameplay. Check menu transitions, the wrist HUD and both eyes.
`SKYRECOMP_VR_PACE_TRACE=1` logs presentation costs. Run the bounds test
with `clang -std=c11 -Iruntime/vr tools/test_vr_panel_bounds.c -lm -o /tmp/test_vr_panel_bounds && /tmp/test_vr_panel_bounds`.

### First person and camera comfort

Quest prefers first person when the game supplies a valid player eye
position. The game camera still takes over for distant shots, flight and
some interactions. The View section of VR Options includes a slider for
**3rd Person Vignette**. Existing preferences override platform defaults.

The vignette follows the movement of the game camera before head tracking.
It darkens the edges of both eyes during third-person motion and fades
out at rest or when first person resumes. The HUD is drawn separately.
The effect is disabled while paused, in the options menu and during
flat video. Set the slider to 0 to disable it everywhere.

For a sharper image at a higher GPU cost, merge these settings into
`skyrecomp.ini`. Keep the global keys above the section headers. The
fixed scale uses the OpenXR eye size even when the frame rate drops.
The filter settings affect how existing textures are displayed.

```ini
aniso = 4
watercolor_filter = off
vr_foveation = 0

[VR]
view_mode = 1
third_person_vignette = 1.00
dynamic_resolution = false
resolution_scale = 1.00
```

To prioritize frame rate again, set `dynamic_resolution = true`.
The vignette and texture filtering can be configured independently.

### Quest Touch controls

Press the right thumbstick for the game's X button. In first person,
a horizontal flick turns once in snap mode. Recenter the stick before
turning again. Up and down select the D-pad without turning. Smooth
turning remains available in VR Options.

For a temporary third-person camera during first-person play, hold
the left stick click and push the right stick down within 0.6 seconds.
Release and centre both controls. Repeat to return to automatic camera
selection. Let the left stick centre after a sequence before moving again.

Hold the left stick click for 0.6 seconds to toggle settings. Lightly
squeeze either trigger to point, then press past 55% to click. Keep
holding to drag. Release below 35% before clicking again. The settings
overlay captures both sticks and triggers. After closing the overlay
or regaining focus, release held controls before using them again.

Reach for a door handle with either hand. Squeeze the grip, twist
until you feel a click, then swing the door while holding the grip.
The default mode also accepts A. Under **Door Opening**, **Handle
Reach** sets the grab distance (20–60 cm, default 40) and **Handle
Twist** sets the wrist angle (30–90 degrees, default 60). The
corresponding `[VR]` keys are `door_reach_cm` and `door_turn_degrees`.

Run the portable interaction checks from the project root.

```sh
clang -std=c11 -O2 -Iruntime/vr tools/test_vr_interaction.c -lm -o /tmp/test_interaction
/tmp/test_interaction
```

On a Linux host with Clang, run the extended regression suite without a
headset or game files. It covers the camera, arm visibility, item and
sword input, display timing, vertex translation and stereo geometry.
Use `SANITIZE=1` to enable AddressSanitizer and UndefinedBehaviorSanitizer.

```sh
bash tools/check_quest_runtime.sh
```

For in-game verification, follow the [campaign checks](quest-campaign-qa.md).

### Stability checks

- The guest address range is virtual memory. Compare Android process PSS
  from `adb shell dumpsys meminfo io.github.skyrecomp.quest` with the
  separate Vulkan Memory Allocator (VMA) figures in the app log. They
  overlap and should not be added together.
- Check that the stereo session stops on standby and restarts on wake.
  SDL pauses audio in the background. The freeze watchdog ignores that
  interval and grants a fresh timeout after the activity resumes.
- Press and hold the left stick, then lose focus before releasing it.
  The incomplete gesture should not toggle settings or become a tap.
  The input sampling test also checks paired controller attributes and
  that an open menu captures the controller's movie buttons.
- Play the opening normally. The first viewing can be mandatory. Do not
  force a seek through a timed story sequence.
- Repeat the map and inventory checks with a save near the Loftwing
  quest. Check Mia's face by day and the nearby trees against the
  same scene. These [reported issues](video-review.md) still need
  scene-specific validation.

No game files or generated Nintendo code belong in a distributable APK.
