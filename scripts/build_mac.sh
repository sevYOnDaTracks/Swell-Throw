#!/bin/bash
# Compile Swell Throw (VST3 + AU + Standalone, binaire universel) et signe en ad hoc.
set -e
cd "$(dirname "$0")/.."
command -v cmake >/dev/null || { echo "CMake manquant : brew install cmake"; exit 1; }
cmake -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --target SwellThrow_VST3 SwellThrow_AU SwellThrow_Standalone -j "$(sysctl -n hw.ncpu)"
A=build-release/SwellThrow_artefacts/Release
find "$A" -name '._*' -delete
for b in "$A/VST3/Swell Throw.vst3" "$A/AU/Swell Throw.component" "$A/Standalone/Swell Throw.app"; do
    xattr -cr "$b"; codesign --force --deep -s - "$b"
done
echo "OK : $A"
