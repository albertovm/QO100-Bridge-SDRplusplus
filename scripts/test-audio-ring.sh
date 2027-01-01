#!/bin/zsh
set -euo pipefail
root="${0:A:h:h}"
mkdir -p "$root/.build"
clang++ -std=c++17 -Wall -Wextra -I "$root/include" "$root/tests/audio_capture_ring.cpp" -o "$root/.build/audio-ring-test"
"$root/.build/audio-ring-test"
echo "Audio ring tests passed"
