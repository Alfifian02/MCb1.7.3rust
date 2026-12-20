#!/data/data/com.termux/files/usr/bin/bash
# Cari berkas game yang mendefinisikan hook judul (title.*) lalu kemas untuk dikirim.
# Mencari menurut ISI (UTF-8 dan UTF-16LE, termasuk string di dalam bytecode TJS2), bukan nama berkas.
SRC="${1:-$HOME/storage/shared/out_extracted/out}"
DST="$HOME/k2_kirim2"
ZIP="$HOME/storage/shared/Download/k2_kirim2.zip"
MAXKB="${MAXKB:-3000}"
POLA=(${POLA_UJI:-"title.init" "title.start" "title.logo" "title.movie" "title.loop" "title.game" "title_bg"})

[ -d "$SRC" ] || { echo "Folder tidak ada: $SRC"; exit 1; }
command -v zip >/dev/null || pkg install -y zip
rm -rf "$DST"; mkdir -p "$DST"; : > "$DST/_ditemukan.txt"; : > "$DST/_tidak_ada.txt"

# "abc" -> pola PCRE UTF-16LE: a\x00b\x00c\x00 ; titik dan tanda lain di-escape
u16() {   # tiap karakter ASCII diikuti \x00; karakter khusus regex di-escape SEBELUM \x00 ditambahkan
  local s="$1" out="" c i
  for ((i=0; i<${#s}; i++)); do
    c="${s:i:1}"
    case "$c" in
      [.\\\[\]\*\^\$\+\?\(\)\{\}\|/]) out+="\\$c\\x00" ;;
      *) out+="$c\\x00" ;;
    esac
  done
  printf '%s' "$out"
}
u8() { printf '%s' "$1" | sed -e 's/[][\.*^$+?(){}|\\\/]/\\&/g'; }

cd "$SRC" || exit 1
ALL="$DST/_semua.lst"; : > "$ALL"
for p in "${POLA[@]}"; do
  n=0
  while IFS= read -r -d '' f; do
    f="${f#./}"; echo "$f" >> "$ALL"; echo "[$p] $f" >> "$DST/_ditemukan.txt"; n=$((n+1))
  done < <(find . -type f -size -${MAXKB}k -print0 | xargs -0 grep -laP -- "$(u8 "$p")|$(u16 "$p")" 2>/dev/null | tr '\n' '\0')
  [ "$n" -eq 0 ] && echo "$p" >> "$DST/_tidak_ada.txt"
done

# berkas tetap: pemuat UI dan semua berkas ber-nama 'title' / 'ui' yang kecil
find . -type f -size -${MAXKB}k \( -iname 'UILoader*' -o -iname '*title*' -o -iname 'uiload*' -o -iname 'sysmanager*' -o -iname 'systemmanager*' \) -print | sed 's|^\./||' >> "$ALL"

sort -u "$ALL" | while IFS= read -r f; do [ -f "$f" ] && cp --parents "$f" "$DST/"; done
rm -f "$DST/_semua.lst"
rm -f "$ZIP"; (cd "$DST" && zip -qr "$ZIP" .)
echo "== berkas terkemas: $(find "$DST" -type f ! -name '_*' | wc -l)"
echo "== pola tanpa hasil:"; cat "$DST/_tidak_ada.txt"
echo "== contoh temuan:"; head -15 "$DST/_ditemukan.txt"
ls -lh "$ZIP"
