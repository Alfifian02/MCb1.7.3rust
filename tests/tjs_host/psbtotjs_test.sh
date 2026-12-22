#!/bin/bash
# Uji konverter PSB->TJS. Butuh objek mesin TJS2 (jalankan dulu build_and_run.sh agar work/obj ada).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work"
[ -f "$W/flags.txt" ] || { echo "jalankan dulu: bash $HERE/build_and_run.sh"; exit 2; }
F=$(cat "$W/flags.txt")
g++ $F -I"$HERE/../../src/plugins" -c "$HERE/psbtotjs_test.cpp" -o "$W/psbtotjs_test.o"
g++ "$W/psbtotjs_test.o" $(ls "$W"/obj/*.o | grep -v zz_runner) -o "$W/psbtotjs_test"
"$W/psbtotjs_test"
