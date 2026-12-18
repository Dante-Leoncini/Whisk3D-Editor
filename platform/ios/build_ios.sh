#!/usr/bin/env bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="${W3D_IOS_BUILD_DIR:-$HERE/build}"

if ! command -v xcodebuild >/dev/null || ! xcrun --sdk iphoneos --show-sdk-path >/dev/null; then
    echo "Se necesita macOS con Xcode y el SDK de iOS."
    exit 1
fi
cmake -S "$ROOT" -B "$BUILD" -G Xcode \
    -DCMAKE_SYSTEM_NAME=iOS \
    -DCMAKE_OSX_SYSROOT=iphoneos \
    -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
    -DW3D_BUILD_TESTS=OFF \
    -DW3D_IOS_BUILD_NUMBER="${W3D_IOS_BUILD_NUMBER:-1}" \
    "$@"
cmake --build "$BUILD" --config Release --target whisk3d --parallel "${W3D_JOBS:-3}"
find "$BUILD" -type d -name Whisk3D.app -print
