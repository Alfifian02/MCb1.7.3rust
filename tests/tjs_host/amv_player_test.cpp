// g++ -std=c++14 -O1 -g -fsanitize=thread -Isrc/plugins -Isrc/core/utils tests/tjs_host/amv_player_test.cpp -lz -lpthread
#include "amv/AMVPlayer.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(int, char **argv) {
	FILE *fp = fopen(argv[1], "rb"); fseek(fp, 0, SEEK_END); std::vector<uint8_t> b(ftell(fp)); rewind(fp);
	if (fread(b.data(), 1, b.size(), fp) != b.size()) return 1;
	amv::Player p; if (!p.decoder.init(b.data(), b.size())) return 2;
	std::vector<std::pair<size_t, size_t> > ix;
	for (size_t o = p.decoder.header.size; o + 8 <= b.size();) { size_t n = amv::u32(&b[o + 4]); if (n > b.size() - o - 8) break; ix.push_back({o + 8, n}); o += 8 + n; }
	const int count = (int)ix.size() < 12 ? (int)ix.size() : 12;
	auto read = [&](int i, std::vector<uint8_t> &out) { assert(i >= 0 && i < count); out.assign(&b[ix[i].first], &b[ix[i].first] + ix[i].second); return true; };
	amv::Decoder ref; ref.init(b.data(), b.size()); amv::Frame want;
	auto serial = [](int n, const std::function<void(int)> &f) { for (int i = 0; i < n; i++) f(i); };
	int hits = 0, shows = 0;
	// urut, melompat seperti skrip saat tertinggal, mengulang dari awal
	const int seq[] = {0,1,2,3,4,7,10,0,1,2,9,11,3,4,5,6};
	for (int round = 0; round < 2; round++) for (int w : seq) {
		if (w >= count) continue;
		const int used = p.show(w, count, round == 1, read); shows++; hits += p.hit;
		assert(used >= 0 && std::abs(used - w) <= 2);
		ref.decode(&b[ix[used].first], ix[used].second, want, 1, serial);
		assert(want.rgba == p.frame().rgba && want.w == p.frame().w && want.x == p.frame().x);
	}
	p.reset(); assert(p.show(0, count, false, read) == 0 && !p.hit);
	printf("LULUS: %d dari %d frame sudah siap dari latar\n", hits, shows);
	return 0;   // Player dihancurkan saat thread latar mungkin masih jalan
}
