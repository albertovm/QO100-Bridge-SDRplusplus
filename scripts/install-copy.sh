#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
source="${SDRPP_APP:-/Applications/ Radio/SDR++.app}"
dest="${1:-$HOME/Applications/SDR++ QO100.app}"
support="$HOME/Library/Application Support"
seed="${SDRPP_SEED:-$support/sdrpp}"
profile="$support/sdrpp-qo100"
link="$support/qo100"
[[ -d "$source/Contents/Plugins" ]] || { echo "SDR++ not found: $source" >&2; exit 1; }
[[ -f "$seed/config.json" ]] || { echo "Open SDR++ once or set SDRPP_SEED to its config directory." >&2; exit 1; }
[[ -f "$root/dist/Plugins/qo100_bridge.dylib" && -f "$root/dist/Plugins/plutosdr_source.dylib" ]] || { echo "Build first." >&2; exit 1; }
[[ ! -e "$dest" ]] || { echo "Destination already exists: $dest" >&2; exit 1; }
if [[ -e "$link" || -L "$link" ]]; then
  [[ -L "$link" && "${link:A}" == "${profile:A}" ]] || { echo "Unexpected existing path: $link" >&2; exit 1; }
fi
mkdir -p "${dest:h}"
ditto --noextattr --norsrc "$source" "$dest"
cp "$root/dist/Plugins/qo100_bridge.dylib" "$dest/Contents/Plugins/"
cp "$root/dist/Plugins/plutosdr_source.dylib" "$dest/Contents/Plugins/"
plist="$dest/Contents/Info.plist"
/usr/libexec/PlistBuddy -c 'Print :NSMicrophoneUsageDescription' "$plist" >/dev/null 2>&1 || \
  /usr/libexec/PlistBuddy -c 'Add :NSMicrophoneUsageDescription string QO100 reads the selected virtual audio cable for TX.' "$plist"
"$root/scripts/configure-copy.sh" "$dest" "$seed"
if [[ ! -d "$profile" ]]; then
  mkdir -p "$profile"
  cp "$dest/Contents/Resources/QO100-default-config/"*.json "$profile/"
fi
[[ -L "$link" ]] || ln -s sdrpp-qo100 "$link"
codesign --verify --deep --strict "$dest"
echo "Created $dest. Original SDR++ and any existing QO100 profile were left untouched."
