#!/bin/bash
# Uji Scripts.foreach (ScriptsForeach.h) di mesin TJS2 repo, host saja (g++). MODE=old menjalankan perilaku LAMA (bukti bug).
# Pakai: tests/tjs_host/foreach_test.sh [old]
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; W="$HERE/work_foreach"; mkdir -p "$W/obj"
EXTRA=""; [ "$1" = old ] && EXTRA="-DOLD_FOREACH"
F="-std=c++14 -w -fpermissive -O0 -DTJS_NO_REGEXP -DTJS_TEXT_OUT_CRLF=0 $EXTRA -include $HERE/force.h -I$ROOT/src/core -I$ROOT/src/core/tjs2 -I$ROOT/src/core/utils -I$ROOT/src/core/environ -I$ROOT/src/core/base"
if [ ! -f "$W/obj/.done" ]; then
python3 - "$ROOT/src/core/tjs2/tjsConfig.cpp" "$W/tjsConfig_host.cpp" <<'PY'
import sys
s=open(sys.argv[1],encoding='latin-1').read(); o='va_list *pap = (va_list *)&ap;'
assert o in s; open(sys.argv[2],'w',encoding='latin-1').write(s.replace(o,'va_list apc; va_copy(apc, ap); va_list *pap = &apc;'))
PY
for f in "$ROOT"/src/core/tjs2/*.cpp; do b=$(basename "$f" .cpp); [ "$b" = tjsConfig ] && continue; echo "g++ $F -c $f -o $W/obj/$b.o"; done | xargs -P8 -I{} sh -c '{}'
g++ $F -c "$W/tjsConfig_host.cpp" -o "$W/obj/tjsConfig.o"; touch "$W/obj/.done"
fi
g++ $F -c "$HERE/foreach_runner.cpp" -o "$W/zz_runner.o"
g++ "$W"/obj/*.o "$W/zz_runner.o" -o "$W/runner"
( cd "$W" && ./runner "${TJS:-$HERE/foreach_test.tjs}" ) || true
