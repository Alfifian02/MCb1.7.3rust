// Fuzz parser PSB (MotionCore.h): potongan prefiks dan mutasi acak tidak boleh crash/UB/baca di luar batas (ASan+UBSan).
#include "../../src/plugins/motion/MotionCore.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
int main(int argc, char **argv) {
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	size_t span = argc > 2 ? (size_t)atol(argv[2]) : 4096; if (span > d.size()) span = d.size();
	{ psb::File ok; if (!ok.load(d.data(), d.size())) { printf("berkas asli gagal: %s\n", ok.error().c_str()); return 1; } printf("berkas asli OK (%zu byte)\n", d.size()); }
	int okc = 0, bad = 0;
	for (size_t n = 0; n < span; n += 7) { psb::File x; (x.load(d.data(), n) ? okc : bad)++; }           // prefiks pendek
	printf("prefiks: %d diterima, %d ditolak\n", okc, bad);
	srand(4321); int cnt = 0, accepted = 0;
	for (int it = 0; it < 30000; it++) {
		std::vector<uint8_t> m = d; int k = 1 + rand() % 6;
		while (k--) m[rand() % span] = (uint8_t)rand();                                                  // mutasi di area header/nama/entri
		psb::File x; if (x.load(m.data(), m.size())) accepted++;
		cnt++;
	}
	printf("%d mutasi acak tanpa crash (%d masih terurai valid)\n", cnt, accepted);
	// RL: input acak tidak boleh menulis di luar batas
	srand(99); for (int it = 0; it < 20000; it++) { std::vector<uint8_t> s(1 + rand() % 64); for (auto &b : s) b = (uint8_t)rand(); std::vector<uint8_t> out; psb::rlDecode(s.data(), s.size(), (size_t)(rand() % 512) * 4, out); }
	printf("20000 input RL acak tanpa crash\nSEMUA LOLOS\n");
	return 0;
}
