#!/bin/bash
# Uji kesetaraan blitIcon multi-thread (S20) vs asli S19. Tidak butuh berkas game.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; W="$HERE/work_blit"; mkdir -p "$W"
g++ -std=c++14 -O2 -g -pthread -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wall -Wextra "$HERE/blit_parallel_test.cpp" -o "$W/blit_asan"
"$W/blit_asan"
if g++ -std=c++14 -O1 -g -pthread -fsanitize=thread "$HERE/blit_parallel_test.cpp" -o "$W/blit_tsan" 2>/dev/null; then
  "$W/blit_tsan"
else
  echo "(ThreadSanitizer tidak tersedia, dilewati)"
fi
g++ -std=c++11 -O2 -pthread -fsyntax-only "$HERE/blit_parallel_test.cpp" && echo "sintaks C++11 OK (standar yang dipakai CMake proyek)"
