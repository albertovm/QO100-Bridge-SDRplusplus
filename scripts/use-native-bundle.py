#!/usr/bin/env python3
"""Use the SDR++ executable as the macOS bundle's main executable."""
import pathlib
import plistlib
import sys

app = pathlib.Path(sys.argv[1])
core = app / "Contents/Frameworks/libsdrpp_core.dylib"
data = core.read_bytes()
old = b"/Library/Application Support/sdrpp\0"
new = b"/Library/Application Support/qo100\0"
if data.count(old) != 1 or len(old) != len(new):
    raise SystemExit("Unexpected SDR++ default root string")
core.write_bytes(data.replace(old, new, 1))
plist = app / "Contents/Info.plist"
with plist.open("rb") as f:
    info = plistlib.load(f)
info["CFBundleExecutable"] = "sdrpp"
with plist.open("wb") as f:
    plistlib.dump(info, f)
