#!/bin/bash
# Uji golden compositePixel vs Pillow. Butuh g++, python3, numpy, Pillow.
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work_motion"; mkdir -p "$W"
g++ -std=c++14 -O2 -Wall "$HERE/composite_test.cpp" -o "$W/composite_test" && "$W/composite_test" "$W/composite.bin" && python3 "$HERE/composite_compare.py" "$W/composite.bin"
