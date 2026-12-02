#!/bin/bash
# Uji LogFileUtil.h di host (g++ saja). Pakai: tests/tjs_host/logfile_test.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work_log"; rm -rf "$W"; mkdir -p "$W/tmp"
g++ -std=c++14 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra "$HERE/logfile_test.cpp" -o "$W/logfile_test"
"$W/logfile_test" "$W/tmp"
