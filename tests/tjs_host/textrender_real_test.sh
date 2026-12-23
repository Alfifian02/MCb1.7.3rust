#!/bin/bash
# Uji kelas TextRenderBase dengan bytecode asli game. Pakai: textrender_real_test.sh textrender.tjs langrender.tjs
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; W="$HERE/work_foreach"
[ -f "$W/obj/.done" ] || "$HERE/foreach_test.sh" >/dev/null
F="-std=c++14 -w -fpermissive -O0 -DTJS_NO_REGEXP -DTJS_TEXT_OUT_CRLF=0 -include $HERE/force.h -I$HERE/ncbshim -I$ROOT/src/plugins -I$ROOT/src/core -I$ROOT/src/core/tjs2 -I$ROOT/src/core/utils -I$ROOT/src/core/environ -I$ROOT/src/core/base"
cp "$ROOT/src/plugins/textrender_stub.cpp" "$W/"; cp "$HERE/textrender_real_test.cpp" "$W/"   # salinan: agar #include ncbind memakai tiruan
g++ $F -I"$W" -c "$W/textrender_real_test.cpp" -o "$W/tr_test.o"
g++ "$W"/obj/*.o "$W/tr_test.o" -o "$W/tr_test"
"$W/tr_test" "$1" "$2" "$HERE/textrender_real_test.tjs"
