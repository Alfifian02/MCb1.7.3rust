// ScnCache.h -- cache pohon TJS hasil konversi skenario .scn.  [k2-S38]
// StorageData membuat PSBFile baru tiap kali (tombol chapter, muat save); konversi + pembuangan pohon +-1,5 dtk.
// Catatan: pohon dipakai bersama. Berkas skenario hanya dibaca skrip; karena itu HANYA .scn yang di-cache.
#ifndef ScnCacheH
#define ScnCacheH
#include "tjsCommHead.h"
#include "tjsVariant.h"
#include <list>

namespace psbtjs {
class ScnCache {
	struct Entry { ttstr key; tTJSVariant root; size_t bytes; };
	std::list<Entry> items;   // terbaru di depan
	size_t total, maxBytes, maxItems;
public:
	// batas dihitung dari ukuran berkas asal (memori objek TJS jauh lebih besar, jadi sengaja kecil)
	ScnCache(size_t mb = 6 << 20, size_t mi = 6) : total(0), maxBytes(mb), maxItems(mi) {}
	static bool cacheable(const ttstr &name) {
		tjs_int n = name.GetLen(); if(n < 4) return false;
		const tjs_char *p = name.c_str() + n - 4;
		return p[0] == TJS_W('.') && (p[1] | 32) == TJS_W('s') && (p[2] | 32) == TJS_W('c') && (p[3] | 32) == TJS_W('n');
	}
	bool get(const ttstr &key, tTJSVariant &root, size_t &bytes) {
		for(auto i = items.begin(); i != items.end(); ++i) if(i->key == key) {
			items.splice(items.begin(), items, i); root = items.front().root; bytes = items.front().bytes; return true;
		}
		return false;
	}
	void put(const ttstr &key, const tTJSVariant &root, size_t bytes) {
		tTJSVariant dummy; size_t b; if(get(key, dummy, b)) return;
		items.push_front(Entry{ key, root, bytes }); total += bytes;
		while(items.size() > 1 && (total > maxBytes || items.size() > maxItems)) { total -= items.back().bytes; items.pop_back(); }
	}
	size_t count() const { return items.size(); }
};
} // namespace psbtjs
#endif
