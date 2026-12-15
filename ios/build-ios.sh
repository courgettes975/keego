#!/bin/bash
# KEEGO iOS / iPadOS : configure et compile l'application tactile (iPhone, iPad) sur un Mac.
# Pre-requis : Xcode, Qt 6.8.3 pour iOS ET pour macOS (outils hotes), dependances vcpkg arm64-ios
# (botan, minizip, zlib). Voir docs/keego-ios.md.
#
# Usage : ios/build-ios.sh [--sign]     (sans --sign : compilation non signee, pour verification)
set -euo pipefail

B="${KEEGO_BUILD_DIR:-$HOME/keego-build}"            # dossier de travail
SRC_DIR="$(cd "$(dirname "$0")" && pwd)"             # dossier ios/ du depot
QT_IOS="${QT_IOS:-$B/Qt/6.8.3/ios}"
QT_HOST="${QT_HOST:-$B/Qt/6.8.3/macos}"
DEPS="${KEEGO_IOS_DEPS:-$B/vcpkg-ios/arm64-ios}"
OUT="$B/build-ios-app"
export PATH="$B/bin:$B/venv/bin:$PATH"

rm -rf "$OUT"
cmake -S "$SRC_DIR" -B "$OUT" -G Xcode \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$QT_IOS/lib/cmake/Qt6/qt.toolchain.cmake" \
  -DQT_HOST_PATH="$QT_HOST" \
  -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
  "-DCMAKE_PREFIX_PATH=$QT_IOS;$DEPS" "-DCMAKE_FIND_ROOT_PATH=$DEPS"

if [ "${1:-}" = "--sign" ]; then
  echo "Ouvrez $OUT/keego-ios.xcodeproj dans Xcode, choisissez votre equipe (Signing & Capabilities) puis Run."
else
  cmake --build "$OUT" --config Release -- -sdk iphoneos CODE_SIGNING_ALLOWED=NO CODE_SIGNING_REQUIRED=NO
  lipo -info "$OUT/Release-iphoneos/KEEGO.app/KEEGO"
fi
