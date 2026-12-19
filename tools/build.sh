#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $(uname -s) == Darwin ]] || { echo "This app bundle requires macOS." >&2; exit 1; }
[[ $(uname -m) == arm64 ]] || { echo "Build the Apple silicon app in a native arm64 shell." >&2; exit 1; }
command -v clang++ >/dev/null
command -v python3 >/dev/null
mkdir -p build dist
portable="$PWD/build/portable/deps"
flags=(CFG=default)
if [[ -z ${SIM3D_DEPS:-} && -f "$portable/lib/libSDL3.dylib" && -f "$portable/lib/libpng.a" && -f "$portable/lib/libzstd.dylib" ]]; then
    export SIM3D_DEPS="$portable"
    export MACOSX_DEPLOYMENT_TARGET=13.0
fi
if [[ -n ${SIM3D_DEPS:-} ]]; then
    flags+=("HOMEBREW_PREFIX=$SIM3D_DEPS"
            "LDFLAGS=-L$SIM3D_DEPS/lib -framework OpenGL -lzstd")
else
    command -v brew >/dev/null || { echo 'Install Homebrew and run brew install sdl3 zstd libpng.' >&2; exit 1; }
    for dependency in sdl3 zstd libpng; do
        if [[ $dependency == libpng && -f build/deps/lib/libpng.a ]]; then continue; fi
        [[ -d "$(brew --prefix "$dependency")/lib" ]] || {
            echo "Missing dependency: brew install $dependency" >&2
            exit 1
        }
    done
fi
if ! make -C engine -j"${JOBS:-8}" "${flags[@]}" > build/pak-sprites-build.log 2>&1; then
    grep -m 20 'error:' build/pak-sprites-build.log >&2 || true
    tail -40 build/pak-sprites-build.log >&2
    exit 1
fi
if [[ ${1:-} == --engine-only ]]; then exit 0; fi
python3 tools/package_pak3d_from_2d.py "$@"
