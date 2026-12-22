#!/bin/bash
# Butuh objek mesin TJS2 (jalankan dulu build_and_run.sh agar work/obj ada). tjsDictionary/tjsArray dibangun ulang dari sumber terkini.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work"; T="$HERE/../../src/core/tjs2"
[ -f "$W/flags.txt" ] || { echo "jalankan dulu: bash $HERE/build_and_run.sh"; exit 2; }
F=$(cat "$W/flags.txt")
for b in tjsDictionary tjsArray; do g++ $F -c "$T/$b.cpp" -o "$W/obj/$b.o"; done
g++ $F -I"$HERE/../../src/core/base" -c "$HERE/engine_shims_test.cpp" -o "$W/engine_shims_test.o"
g++ "$W/engine_shims_test.o" $(ls "$W"/obj/*.o | grep -v zz_runner) -o "$W/engine_shims_test"
"$W/engine_shims_test"
