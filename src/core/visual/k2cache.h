#pragma once
// [k2-S47] Tembolok hasil operasi gambar mahal (resize sprite, box blur). Game menghitung ulang gambar yang sama
// tiap baris dialog. Kunci = hash ISI piksel sumber + ukuran + parameter, jadi sumber yang berubah tidak pernah
// memakai hasil lama. LRU dengan batas memori. Hanya dipakai dari thread utama.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <list>
#include <new>
#include <vector>
namespace k2cache {
struct Key {
	uint64_t hash; int sw, sh, dw, dh, param;
	bool operator==(const Key &o) const { return hash == o.hash && sw == o.sw && sh == o.sh && dw == o.dw && dh == o.dh && param == o.param; }
};
class Cache {
	struct Item { Key key; std::vector<uint8_t> px; };
	std::list<Item> items;   // depan = paling baru dipakai
	size_t total = 0, cap;
public:
	explicit Cache(size_t capacity = 64u << 20) : cap(capacity) {}
	bool get(const Key &k, uint8_t *dst, ptrdiff_t pitch) {
		for (auto it = items.begin(); it != items.end(); ++it) {
			if (!(it->key == k)) continue;
			size_t row = (size_t)k.dw * 4;
			for (int y = 0; y < k.dh; y++) memcpy(dst + y * pitch, &it->px[y * row], row);
			items.splice(items.begin(), items, it);
			return true;
		}
		return false;
	}
	void put(const Key &k, const uint8_t *src, ptrdiff_t pitch) {
		size_t row = (size_t)k.dw * 4, size = row * k.dh;
		if (!size || size > cap / 4) return;
		while (total + size > cap && !items.empty()) { total -= items.back().px.size(); items.pop_back(); }
		try {
			items.push_front(Item{ k, std::vector<uint8_t>(size) });
		} catch (const std::bad_alloc &) { items.clear(); total = 0; return; }   // memori sempit: lepaskan semua
		for (int y = 0; y < k.dh; y++) memcpy(&items.front().px[y * row], src + y * pitch, row);
		total += size;
	}
	size_t bytes() const { return total; }
};
inline Cache &global() { static Cache c; return c; }
}
