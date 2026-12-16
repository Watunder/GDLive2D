#!/usr/bin/env bash
#
# Build the iOS GDExtension as an xcframework for Godot.
#
#   bash misc/scripts/build_xcframework.sh <target> <jobs>
#
# Requires macOS with a full Xcode installation.

set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/../.."

if [[ $# -ne 2 ]]; then
    echo "usage: $0 <target> <jobs>" >&2
    exit 1
fi

xcrun --sdk iphoneos --show-sdk-path >/dev/null || {
    echo "The iOS SDK was not found." >&2
    exit 1
}

NAME="libgdlive2d"
TARGET="$1"
JOBS="$2"

mkdir -p addons/gdlive2d/bin

scons platform=ios target="$TARGET" arch=arm64 ios_simulator=no -j"$JOBS"
scons platform=ios target="$TARGET" arch=x86_64 ios_simulator=yes -j"$JOBS"
scons platform=ios target="$TARGET" arch=arm64 ios_simulator=yes -j"$JOBS"

# An xcframework takes one library per platform, so merge the simulator slices.
lipo -create \
    "bin/$NAME.ios.$TARGET.x86_64.simulator.dylib" \
    "bin/$NAME.ios.$TARGET.arm64.simulator.dylib" \
    -output "bin/$NAME.ios.$TARGET.universal.simulator.dylib"

rm -rf "addons/gdlive2d/bin/$NAME.ios.$TARGET.xcframework"
xcodebuild -create-xcframework \
    -library "bin/$NAME.ios.$TARGET.arm64.dylib" \
    -library "bin/$NAME.ios.$TARGET.universal.simulator.dylib" \
    -output "addons/gdlive2d/bin/$NAME.ios.$TARGET.xcframework"

rm -f "addons/gdlive2d/bin/$NAME.ios.$TARGET"*.dylib
