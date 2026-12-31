#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
source="${SDRPP_APP:-/Applications/ Radio/SDR++.app}"
dest="${1:-$HOME/Applications/SDR++ QO100.app}"
[[ -d "$source/Contents/Plugins" ]] || { echo "SDR++ app not found: $source" >&2; exit 1; }
[[ -f "$root/dist/Plugins/qo100_bridge.dylib" ]] || { echo "Build the module first" >&2; exit 1; }
[[ ! -e "$dest" ]] || { echo "Destination already exists: $dest" >&2; exit 1; }
mkdir -p "${dest:h}"
ditto --noextattr --norsrc "$source" "$dest"
cp "$root/dist/Plugins/qo100_bridge.dylib" "$dest/Contents/Plugins/"
cp -R "$root/dist/Plugins/qo100_bridge_deps" "$dest/Contents/Plugins/"
plist="$dest/Contents/Info.plist"
/usr/libexec/PlistBuddy -c 'Print :NSMicrophoneUsageDescription' "$plist" >/dev/null 2>&1 || \
  /usr/libexec/PlistBuddy -c 'Add :NSMicrophoneUsageDescription string QO100 reads the selected virtual audio cable for TX.' "$plist"
codesign --force --sign - "$dest"
codesign --verify --deep --strict "$dest"
echo "Created $dest. Original SDR++ was left untouched. Open the copy manually."
