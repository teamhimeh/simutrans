#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
clang++ -std=c++17 -O1 -g -fsanitize=address,undefined engine/tests/test_schedule_median.cc engine/dataobj/schedule_entry.cc -o build/test_schedule_median
./build/test_schedule_median
clang++ -std=c++17 -O1 -g -fsanitize=address,undefined tests/core_tests.cc -o build/core-tests
./build/core-tests
for test_name in display_rules support_shape rail_tracks rail_motion road_transitions rail_bends vehicle_motion mesh_indices passenger_doors way_fittings platforms bridge_spans shader_keywords pak_sprites pak_bridge pak_vehicle pak_building pak_mapping cab_pack pak_startup_paths pak_startup_catalog; do
    clang++ -std=c++17 -O1 -g -fsanitize=address,undefined "tests/${test_name}.cc" -o "build/${test_name}"
    "./build/${test_name}"
done
python3 -m py_compile tools/*.py
python3 tests/test_pak_migration_sample.py
python3 tests/test_package_windows.py
if [[ $(uname -s) == Darwin ]]; then
    python3 tests/test_package_pak_sprites.py
fi
python3 tools/test_rail_assets.py
python3 tools/validate_places.py

# Build.sh provides libpng locally, independently of Homebrew's pkg-config.
if [[ -f build/deps/include/png.h && -f build/deps/lib/libpng.a ]]; then
    export CPATH="$PWD/build/deps/include${CPATH:+:$CPATH}"
    export LIBRARY_PATH="$PWD/build/deps/lib${LIBRARY_PATH:+:$LIBRARY_PATH}"
    python3 engine/tests/test_heightmap_export.py --cxx clang++
fi
for regression in json_unescape keybindings_unicode save_name; do
    python3 "engine/tests/test_${regression}.py" --cxx clang++
done
