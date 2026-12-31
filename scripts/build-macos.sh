#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
deps="$root/.deps"
app="${SDRPP_APP:-/Applications/ Radio/SDR++.app}"
build="$root/.build"
out="$root/dist/Plugins"
cmake -S "$root" -B "$build" \
  -DCMAKE_BUILD_TYPE=Release -DSDRPP_SDK="$deps/SDRPlusPlus" \
  -DVOLK_GENERATED="$deps/generated" -DVOLK_SOURCE="$deps/volk" -DSDRPP_APP="$app"
cmake --build "$build" --parallel
mkdir -p "$out/qo100_bridge_deps"
cp "$build/qo100_bridge.dylib" "$out/qo100_bridge.dylib"
cp "$root/vendor/"*.dylib "$out/qo100_bridge_deps/"
plugin="$out/qo100_bridge.dylib"
iio="$out/qo100_bridge_deps/libiio.dylib"
oldpa="$(otool -L "$plugin" | awk '/libportaudio/ {print $1; exit}')"
install_name_tool -change "$oldpa" '@loader_path/../Frameworks/libportaudio.2.dylib' \
  -change '@executable_path/../Frameworks/libiio.dylib' '@loader_path/qo100_bridge_deps/libiio.dylib' "$plugin"
install_name_tool -id '@loader_path/libiio.dylib' \
  -change '@executable_path/../Frameworks/libusb-1.0.0.dylib' '@loader_path/libusb-1.0.0.dylib' "$iio"
for f in "$out/qo100_bridge_deps/"*.dylib "$plugin"; do codesign --force --sign - "$f"; done
echo "Module package: $root/dist"
