#!/usr/bin/env bash
# Run from an MSYS2 MINGW64 shell. SDL stays local to this checkout.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ${MSYSTEM:-} != MINGW64 || $(g++ -dumpmachine) != x86_64-w64-mingw32 ]]; then
    echo 'Open an MSYS2 MINGW64 shell with the x86_64 GCC toolchain.' >&2
    exit 1
fi
mode=${1:-}
if [[ $# -gt 1 || ($mode != "" && $mode != --bin-only && $mode != --exe-only) ]]; then
    echo "Usage: $0 [--bin-only | --exe-only]" >&2
    exit 1
fi
out=build/windows
version=3.4.16
exe=simutrans-3d.exe
if [[ $mode == --exe-only ]]; then
    archive=SDL3-$version.tar.gz
    checksum=7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68
else
    archive=SDL3-devel-$version-mingw.tar.gz
    checksum=c7ef65bd72eabac6e5b535411dbd8d5824d0aab24fd62ff8812666b336f18a9c
fi
mkdir -p "$out"
if [[ ! -f $out/$archive ]]; then
    curl -fL --retry 3 -o "$out/$archive.part" \
        "https://github.com/libsdl-org/SDL/releases/download/release-$version/$archive"
    echo "$checksum  $out/$archive.part" | sha256sum -c -
    mv "$out/$archive.part" "$out/$archive"
fi
echo "$checksum  $out/$archive" | sha256sum -c -
if [[ $mode == --exe-only ]]; then
    # The MinGW SDK only provides an import library. Build SDL itself for updates
    # that must run without SDL3.dll or the MinGW runtime DLLs.
    src=$out/SDL3-$version
    lib=$out/sdl-static-$version
    tar -xzf "$out/$archive" -C "$out"
    cmake -G Ninja -S "$src" -B "$lib" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
        -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_HIDAPI_LIBUSB=OFF
    cmake --build "$lib" --target SDL3-static --parallel "${JOBS:-8}"

    # Keep objects separate from the SDK build. Always relink against the
    # current archive, which is not a make prerequisite of the executable.
    stage=$(mktemp -d "$out/static.XXXXXX")
    trap 'rm -rf -- "$stage"' EXIT
    sdl_libs="../$lib/libSDL3.a -lm -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8"
    make -C engine -j"${JOBS:-8}" CFG=windows STATIC=1 BUILDDIR=build/windows-static \
        PROGDIR="../$stage" MINGDIR="../$src" SDL_LDFLAGS="$sdl_libs"
    strip "$stage/$exe"
    python3 tools/package_windows.py --exe-only --bin-dir "$stage"
    exit 0
fi
mkdir -p "$out/sdk"
tar -xzf "$out/$archive" -C "$out/sdk" --strip-components=2 "SDL3-$version/x86_64-w64-mingw32"

make -C engine CFG=windows -j"${JOBS:-8}"
# Stage in a fresh folder. Only ship DLLs imported by this exe or its dependencies.
stage=$(mktemp -d "$out/bin.XXXXXX")
strip -o "$stage/$exe" "engine/build/windows/$exe"
mkdir "$stage/licenses"
cp -R "$out/sdk/share/licenses/SDL3" "$stage/licenses/"
queue=("$exe")
for ((i=0; i<${#queue[@]}; ++i)); do
    imports=$(LC_ALL=C objdump -p "$stage/${queue[i]}" | awk '/DLL Name:/ {print $3}')
    for dll in $imports; do
        [[ -f $stage/$dll ]] && continue
        if [[ $dll == SDL3.dll ]]; then
            cp "$out/sdk/bin/$dll" "$stage/"
        elif [[ -f /mingw64/bin/$dll ]]; then
            cp "/mingw64/bin/$dll" "$stage/"
            package=$(pacman -Qoq "/mingw64/bin/$dll")
            notice=${package#mingw-w64-x86_64-}
            if [[ ! -d $stage/licenses/$notice ]]; then
                cp -R "/mingw64/share/licenses/$notice" "$stage/licenses/"
                pacman -Q "$package" >> "$stage/licenses/packages.txt"
            fi
        elif [[ -f $WINDIR/System32/$dll || $dll == api-ms-win-* ]]; then
            continue
        else
            echo "Missing runtime dependency: $dll" >&2
            exit 1
        fi
        queue+=("$dll")
    done
done
echo "SDL3 $version" >> "$stage/licenses/packages.txt"
test -f "$stage/SDL3.dll"
if [[ -e $out/bin ]]; then
    mv "$out/bin" "$out/previous.${stage##*.}"
fi
mv "$stage" "$out/bin"
echo "Built $out/bin/$exe"
if [[ $mode == --bin-only ]]; then exit 0; fi
python3 tools/package_windows.py
