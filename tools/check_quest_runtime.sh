#!/usr/bin/env bash
# Linux host checks. No headset, game files, SDK or generated code required.
set -euo pipefail
cd "$(dirname "$0")/.."
build=$(mktemp -d)
trap 'rm -f "$build/check"; rmdir "$build"' EXIT
flags=(-O2 -Iruntime -Iruntime/vr -Iruntime/nvn/vulkan -ffunction-sections -fdata-sections -Wl,--gc-sections -pthread)
if [[ ${SANITIZE:-0} == 1 ]]; then
    flags+=(-g -fsanitize=address,undefined -fno-sanitize-recover=all)
fi

run_check() {
    local name=$1 compiler=${CC:-clang} standard=gnu11 extension=c
    shift
    if [[ ${1:-} == *.cpp ]]; then
        compiler=${CXX:-clang++}
        standard=c++17
        extension=cpp
    fi
    "$compiler" "-std=$standard" "${flags[@]}" "tools/test_$name.$extension" "$@" -lm -o "$build/check"
    "$build/check"
    printf 'PASS %s\n' "$name"
}

run_check frame_rate runtime/frame_rate.c
run_check quest_dispatch
run_check forward_quest runtime/nvn/maxwell/translate.c
run_check player_eye
run_check vr_aim runtime/hle/vr_aim.c
run_check vr_rig runtime/vr/vr_rig.c -DSKYRECOMP_RIG_CACHE_TEST
run_check vr_joycon runtime/nvn/vulkan/JoyConTranslator.cpp
run_check stereo_camera_hook runtime/nvn/vulkan/StereoCameraHook.cpp
for test in vr_interaction vr_combat vr_arms vr_vignette vr_geometry vr_panel_bounds vr_visibility vr_fade motion; do
    run_check "$test"
done
