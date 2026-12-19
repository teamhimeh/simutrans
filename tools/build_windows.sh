#!/usr/bin/env bash
# Run from an MSYS2 MINGW64 shell. The SDK is local to this checkout.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ${MSYSTEM:-} != MINGW64 || $(g++ -dumpmachine) != x86_64-w64-mingw32 ]]; then
    echo 'Open an MSYS2 MINGW64 shell with the x86_64 GCC toolchain.' >&2
    exit 1
fi
if [[ $# -gt 1 || (${1:-} != "" && ${1:-} != --bin-only) ]]; then
    echo "Usage: $0 [--bin-only]" >&2
    exit 1
fi
out=build/windows
version=3.4.16
archive=SDL3-devel-$version-mingw.tar.gz
checksum=c7ef65bd72eabac6e5b535411dbd8d5824d0aab24fd62ff8812666b336f18a9c
mkdir -p "$out"
if [[ ! -f $out/$archive ]]; then
    curl -fL --retry 3 -o "$out/$archive.part" \
        "https://github.com/libsdl-org/SDL/releases/download/release-$version/$archive"
    echo "$checksum  $out/$archive.part" | sha256sum -c -
    mv "$out/$archive.part" "$out/$archive"
fi
echo "$checksum  $out/$archive" | sha256sum -c -
mkdir -p "$out/sdk"
tar -xzf "$out/$archive" -C "$out/sdk" --strip-components=2 "SDL3-$version/x86_64-w64-mingw32"

make -C engine CFG=windows -j"${JOBS:-8}"
# Stage in a fresh folder. Only ship DLLs imported by this exe or its dependencies.
stage=$(mktemp -d "$out/bin.XXXXXX")
exe=simutrans-3d.exe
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
if [[ ${1:-} == --bin-only ]]; then exit 0; fi
python3 tools/package_windows.py
