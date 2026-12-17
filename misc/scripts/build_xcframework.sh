#!/usr/bin/env bash
#
# Build the iOS GDExtension as an xcframework for Godot.
#
#   Usage: bash misc/scripts/build_xcframework.sh [target] [jobs] [simulator_arch]
#
# Requires: macOS with a full Xcode installation.

set -euo pipefail

cd "$(git rev-parse --show-toplevel)"

xcrun --sdk iphoneos --show-sdk-path >/dev/null || {
    echo "The iOS SDK was not found." >&2
    exit 1
}

NAME="libgdlive2d"
TARGET="${1:-template_debug}"
JOBS="${2:-$(sysctl -n hw.ncpu)}"
SIM_ARCH="${3:-x86_64}"   # Official iOS templates ship an x86_64-only simulator slice.

mkdir -p addons/gdlive2d/bin

scons platform=ios target="$TARGET" arch=arm64 ios_simulator=no -j"$JOBS"
scons platform=ios target="$TARGET" arch="$SIM_ARCH" ios_simulator=yes -j"$JOBS"

rm -rf "addons/gdlive2d/bin/$NAME.ios.$TARGET.xcframework"
xcodebuild -create-xcframework \
    -library "bin/$NAME.ios.$TARGET.arm64.dylib" \
    -library "bin/$NAME.ios.$TARGET.$SIM_ARCH.simulator.dylib" \
    -output "addons/gdlive2d/bin/$NAME.ios.$TARGET.xcframework"

rm -f "addons/gdlive2d/bin/$NAME.ios.$TARGET"*.dylib
