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
mkdir -p "$out"
cp "$build/qo100_bridge.dylib" "$out/qo100_bridge.dylib"
plugin="$out/qo100_bridge.dylib"
oldpa="$(otool -L "$plugin" | awk '/libportaudio/ {print $1; exit}')"
oldiio="$(otool -L "$plugin" | awk '/iio.framework/ {print $1; exit}')"
install_name_tool -change "$oldpa" '@executable_path/../Frameworks/libportaudio.2.dylib' \
  -change "$oldiio" '@executable_path/../Frameworks/iio' "$plugin"
codesign --force --sign - "$plugin"
echo "Bridge module: $plugin"
