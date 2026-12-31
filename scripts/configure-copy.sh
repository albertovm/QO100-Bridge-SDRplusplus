#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
app="${1:?Usage: configure-copy.sh app seed-config-directory}"
seed="${2:?Usage: configure-copy.sh app seed-config-directory}"
[[ -x "$app/Contents/MacOS/sdrpp" && -f "$seed/config.json" ]] || exit 1
mkdir -p "$app/Contents/Resources/QO100-default-config"
cp "$seed/"*.json "$app/Contents/Resources/QO100-default-config/"
python3 - "$app/Contents/Resources/QO100-default-config/config.json" <<'PY'
import json,sys
p=sys.argv[1]
with open(p) as f: c=json.load(f)
c["modulesDirectory"]="../Plugins"
c.setdefault("moduleInstances",{})["QO100 Bridge"]={"module":"qo100_bridge","enabled":True}
c.setdefault("streams",{}).setdefault("Radio",{}).update(sink="QO100 RX Left", muted=False)
with open(p,"w") as f: json.dump(c,f,indent=4)
PY
python3 "$root/scripts/use-native-bundle.py" "$app"
plist="$app/Contents/Info.plist"
/usr/libexec/PlistBuddy -c 'Set :CFBundleDisplayName SDR++ QO100' "$plist"
/usr/libexec/PlistBuddy -c 'Set :CFBundleIdentifier org.albertovm.sdrpp.qo100' "$plist"
/usr/libexec/PlistBuddy -c 'Add :NSLocalNetworkUsageDescription string QO100 connects to the PlutoSDR on the local network.' "$plist" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Add :NSBonjourServices array' "$plist" 2>/dev/null || true
/usr/libexec/PlistBuddy -c 'Add :NSBonjourServices:0 string _iio._tcp' "$plist" 2>/dev/null || true
codesign --force --sign - "$app/Contents/MacOS/sdrpp"
codesign --force --sign - "$app/Contents/Frameworks/libsdrpp_core.dylib"
codesign --force --sign - "$app"
codesign --verify --deep --strict "$app"
