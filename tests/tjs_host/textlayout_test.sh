#!/bin/bash
# Uji tata letak teks (host, tanpa TJS).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work"; mkdir -p "$W"
g++ -std=c++14 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$HERE/../../src/plugins" "$HERE/textlayout_test.cpp" -o "$W/textlayout_test"
"$W/textlayout_test"
