#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
here=$PWD
src=$here/build
mkdir -p "$src/nds"
cp ../melonds-hd/*.{cpp,h,sh,map,txt,md} "$src/nds/"
if [[ -f ../melonds-hd/melonds-backend.tgz ]]; then
    cp ../melonds-hd/melonds-backend.tgz "$src/nds/"
fi
cp ../../app/src/main/cpp/libretro.h "$src/nds/"
cd "$src/nds"
cp "$src/WideMelon.h" .
python3 - <<'PY'
from pathlib import Path
p=Path('WideMelon.h')
s=p.read_text()
p.write_text(s[:s.index('// Immutable')] + '''// SaveDeck: enable only for the lifetime of the GLES renderer.
inline bool active = false;
inline int Width() { return active ? 342 : 256; }

''' + s[s.index('inline bool Enabled'):])
p=Path('CMakeLists.txt')
p.write_text(p.read_text().replace('OUTPUT_NAME melondsds_hd_libretro_android','OUTPUT_NAME libmelonds_wide_libretro_android'))
p=Path('build.sh')
s=p.read_text().split('core=melondsds_hd_libretro_android.so')[0]
p.write_text(s.replace('cmake -S .', '''patch -s -p1 < ../../widemelon.patch
cp WideMelon.h build/source/src/
cmake -S .'''))
PY
bash build.sh
