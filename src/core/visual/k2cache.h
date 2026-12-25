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
// Hash 64-bit sendiri (putaran ala XXH64, 4 lajur): xxhash bawaan proyek hanya menyediakan XXH32.
inline uint64_t mix(uint64_t acc, uint64_t in) {
	acc += in * 0xC2B2AE3D27D4EB4FULL;
	acc = (acc << 31) | (acc >> 33);
	return acc * 0x9E3779B185EBCA87ULL;
}
inline uint64_t hashPixels(const uint8_t *p, ptrdiff_t pitch, int w, int h) {
	uint64_t v[4] = { 1, 2, 3, 4 };
	size_t row = (size_t)w * 4;
	for (int y = 0; y < h; y++) {
		const uint8_t *q = p + y * pitch;
		size_t x = 0;
		for (; x + 32 <= row; x += 32) {
			uint64_t t[4]; memcpy(t, q + x, 32);
			for (int i = 0; i < 4; i++) v[i] = mix(v[i], t[i]);
		}
		for (int i = 0; x < row; x += 4, i = (i + 1) & 3) { uint32_t t; memcpy(&t, q + x, 4); v[i] = mix(v[i], t); }
	}
	uint64_t r = ((uint64_t)(uint32_t)w << 32) | (uint32_t)h;
	for (int i = 0; i < 4; i++) r = mix(r, v[i]) ^ v[i];
	r ^= r >> 33; r *= 0xFF51AFD7ED558CCDULL; r ^= r >> 33;
	return r;
}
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
