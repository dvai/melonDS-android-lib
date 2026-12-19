#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
ndk="$ANDROID_HOME/ndk/27.2.12479018"
bin=$(echo "$ndk"/toolchains/llvm/prebuilt/*/bin)
core=melondsds_hd_libretro_android.so
player=.
assets=build
mkdir -p build
"$bin/aarch64-linux-android26-clang++" -std=c++17 -static-libstdc++ -I"$player" smoke.cpp \
    "$assets/arm64-v8a/$core" -lEGL -lGLESv3 -o build/smoke
dir=$(adb shell mktemp -d /data/local/tmp/savedeck-hd.XXXXXX | tr -d '\r')
[[ "$dir" =~ ^/data/local/tmp/savedeck-hd\.[a-zA-Z0-9]+$ ]] || exit 1
trap 'adb shell "rm -f $dir/smoke $dir/$core && rmdir $dir"' EXIT
adb push build/smoke "$assets/arm64-v8a/$core" "$dir/"
adb shell "cd $dir && chmod 700 smoke && LD_LIBRARY_PATH=. ./smoke"
