#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
mkdir -p "$root/.build"
clang++ -std=c++17 -I "$root/include" "$root/src/cat.cpp" "$root/tests/cat_server.cpp" -o "$root/.build/cat-test"
codesign --force --sign - "$root/.build/cat-test"
python3 "$root/tests/test_cat.py" "$root/.build/cat-test"
