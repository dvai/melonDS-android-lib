#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:?Set ANDROID_HOME to Android SDK}}"
export PATH="$sdk/cmake/3.22.1/bin:$PATH"
cmake -S . -B build -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$sdk/ndk/27.2.12479018/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release
cmake --build build --target melondsds_hd -j6
core=melondsds_hd_libretro_android.so
mkdir -p build/arm64-v8a
cp "build/$core" "build/arm64-v8a/$core"

# Package only tracked files from this checkout. A source ZIP can still
# rebuild the library without Git or a network connection.
if [[ -e ../.git ]]; then
    cd ..
    python3 - <<'PYZIP'
from pathlib import Path
from subprocess import check_output
from zipfile import ZipFile, ZIP_DEFLATED

binary = Path("melonds-hd/build/arm64-v8a/melondsds_hd_libretro_android.so")
paths = check_output(["git", "ls-files", "-z"]).decode().split("\0")
with ZipFile(str(binary) + ".zip", "w", compression=ZIP_DEFLATED) as archive:
    archive.write(binary, binary.name)
    for name in filter(None, paths):
        if Path(name).is_symlink():
            raise ValueError("Refusing to package symlink " + name)
        archive.write(name, "source/" + name)
PYZIP
fi
