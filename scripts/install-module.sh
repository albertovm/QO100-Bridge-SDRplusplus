#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
dest="${1:?Usage: install-module.sh /path/to/SDR++/modules-directory}"
plugin="$root/dist/Plugins/qo100_bridge.dylib"
[[ -f "$plugin" ]] || { echo "Build the bridge first." >&2; exit 1; }
[[ -d "$dest" ]] || { echo "Module directory does not exist: $dest" >&2; exit 1; }
[[ ! -e "$dest/qo100_bridge.dylib" ]] || { echo "Bridge already exists; back it up before updating." >&2; exit 1; }
cp "$plugin" "$dest/qo100_bridge.dylib"
echo "Installed bridge only: $dest/qo100_bridge.dylib"
