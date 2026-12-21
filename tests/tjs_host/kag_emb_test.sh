#!/bin/bash
# Uji tag [emb] (KAGEmbed::Build) vs kode inline lama. Butuh objek mesin TJS2 hasil build_and_run.sh (tests/tjs_host/work/obj + flags.txt).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work"
[ -f "$W/flags.txt" ] || { echo "jalankan dulu: bash $HERE/build_and_run.sh (membuat work/obj)"; exit 2; }
F=$(cat "$W/flags.txt")
g++ $F -I"$HERE/../../src/core/utils" -c "$HERE/kag_emb_test.cpp" -o "$W/kag_emb_test.o"
g++ "$W/kag_emb_test.o" $(ls "$W"/obj/*.o | grep -v zz_runner) -o "$W/kag_emb_test"
"$W/kag_emb_test"
