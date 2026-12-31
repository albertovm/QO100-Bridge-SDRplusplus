#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
deps="$root/.deps"
mkdir -p "$deps"
if [[ ! -d "$deps/SDRPlusPlus/.git" ]]; then
  git clone --filter=blob:none --no-checkout https://github.com/AlexandreRouma/SDRPlusPlus.git "$deps/SDRPlusPlus"
fi
git -C "$deps/SDRPlusPlus" fetch --depth 1 origin cd06c7d19214b6c5250d9d46c21d5294f8d89fa0
git -C "$deps/SDRPlusPlus" checkout --detach FETCH_HEAD
if [[ ! -d "$deps/volk/.git" ]]; then
  git clone --filter=blob:none --no-checkout https://github.com/gnuradio/volk.git "$deps/volk"
fi
git -C "$deps/volk" fetch --depth 1 origin 511fff053e190316919733fb148b70946f139a9e
git -C "$deps/volk" checkout --detach FETCH_HEAD
python3 -m venv "$deps/venv"
"$deps/venv/bin/pip" install mako pyyaml
mkdir -p "$deps/generated/volk"
for name in volk volk_typedefs volk_cpu volk_config_fixed; do
  "$deps/venv/bin/python" "$deps/volk/gen/volk_tmpl_utils.py" \
    --input "$deps/volk/tmpl/$name.tmpl.h" --output "$deps/generated/volk/$name.h"
done
sed -e 's/@VERSION_INFO_MAJOR_VERSION@/3/g' -e 's/@VERSION_INFO_MINOR_VERSION@/3/g' \
    -e 's/@VERSION_INFO_MAINT_VERSION@/0/g' -e 's/@VOLK_VERSION_DECIMAL@/30300/g' \
    "$deps/volk/include/volk/volk_version.h.in" > "$deps/generated/volk/volk_version.h"
echo "SDK ready in $deps"
