#!/bin/bash
# Uji inti .pbd di host (g++ saja). Pakai: tests/tjs_host/pbd_test.sh BERKAS.pbd
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; mkdir -p "$HERE/work_pbd"
g++ -std=c++14 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra "$HERE/pbd_test.cpp" -o "$HERE/work_pbd/pbd_test"
"$HERE/work_pbd/pbd_test" "${1:-$HERE/title_bg0_logo.pbd}"
