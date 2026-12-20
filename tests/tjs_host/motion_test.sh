#!/bin/bash
# Uji golden MotionCore.h (C++) terhadap renderer referensi Python. Pakai: tests/tjs_host/motion_test.sh BERKAS.mtn OBJEK LABEL t1 t2 ...
# Butuh: g++, python3 + numpy + Pillow.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work_motion"; mkdir -p "$W/out"
g++ -std=c++14 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra "$HERE/motion_test.cpp" -o "$W/motion_test"
MTN="$1"; OBJ="$2"; LAB="$3"; shift 3
"$W/motion_test" "$MTN" "$OBJ" "$LAB" "$W/out" "$@"
python3 "$HERE/motion_compare.py" "$MTN" "$OBJ" "$LAB" "$W/out" "$@"
