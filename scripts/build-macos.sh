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
install_name_tool -change "$oldpa" '@loader_path/../Frameworks/libportaudio.2.dylib' \
  -change "$oldiio" '@loader_path/../Frameworks/iio' "$plugin"
cp "$build/pluto-source/plutosdr_source.dylib" "$out/plutosdr_source.dylib"
pluto="$out/plutosdr_source.dylib"
install_name_tool -change '@rpath/iio.framework/Versions/0.25/iio' '@loader_path/../Frameworks/iio' \
  -change '@rpath/ad9361.framework/Versions/0.4/ad9361' '@loader_path/../Frameworks/ad9361' \
  -change '/usr/local/lib/libvolk.3.3.dylib' '@loader_path/../Frameworks/libvolk.3.3.dylib' "$pluto"
for f in "$plugin" "$pluto"; do codesign --force --sign - "$f"; done
echo "Module package: $root/dist"
