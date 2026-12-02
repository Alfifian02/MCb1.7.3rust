// Uji PBDCore.h (parser KBAD100 + blending) -- murni std, tanpa engine.
#include "../../src/core/visual/PBDCore.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <fstream>
#include <iterator>
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("GAGAL: %s\n", msg); fails++; } else printf("ok    : %s\n", msg); } while (0)

static uint32_t px(int a, int r, int g, int b) { return ((uint32_t)a << 24) | (r << 16) | (g << 8) | b; }
static int ch(uint32_t c, int sh) { return (c >> sh) & 255; }

int main(int argc, char **argv) {
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (d.size() < 16) { printf("GAGAL: berkas uji tidak ditemukan/terlalu kecil: %s\n(salin title_bg0_logo.pbd ke tests/tjs_host/ atau beri jalurnya sebagai argumen)\n", argv[1]); return 2; }
	int W, H; std::vector<pbd::Layer> L; std::string err;
	CHECK(pbd::parse(d.data(), d.size(), W, H, L, err), "parse title_bg0_logo.pbd");
	CHECK(W == 1920 && H == 1080, "kanvas 1920x1080");
	CHECK(L.size() == 2, "2 layer");
	CHECK(L.size() == 2 && L[0].file == u"title_logo" && L[1].file == u"title_bg0", "urutan: title_logo (atas), title_bg0 (bawah)");
	CHECK(L.size() == 2 && L[0].opacity == 255 && L[0].visible && L[0].left == 0 && L[0].top == 0, "properti layer");

	// --- blend: dst buram + src setengah transparan, bandingkan dengan referensi float (toleransi 1)
	{
		uint32_t dst[1] = { px(255, 100, 150, 200) };
		uint32_t src[1] = { px(128, 200, 50, 0) };
		pbd::blendOver(dst, 1, 1, src, 1, 1, 0, 0, 255);
		double sa = 128 / 255.0, er = 200 * sa + 100 * (1 - sa), eg = 50 * sa + 150 * (1 - sa), eb = 0 * sa + 200 * (1 - sa);
		CHECK(ch(dst[0], 24) == 255 && std::fabs(ch(dst[0], 16) - er) <= 1 && std::fabs(ch(dst[0], 8) - eg) <= 1 && std::fabs(ch(dst[0], 0) - eb) <= 1, "blend atas dasar buram = referensi float");
	}
	{   // dst transparan -> salin apa adanya
		uint32_t dst[1] = { 0 }, src[1] = { px(77, 10, 20, 30) };
		pbd::blendOver(dst, 1, 1, src, 1, 1, 0, 0, 255);
		CHECK(dst[0] == px(77, 10, 20, 30), "blend ke piksel transparan menyalin piksel");
	}
	{   // alpha dua-duanya sebagian: bandingkan dengan rumus "over" float
		uint32_t dst[1] = { px(100, 40, 80, 120) }, src[1] = { px(150, 200, 100, 0) };
		pbd::blendOver(dst, 1, 1, src, 1, 1, 0, 0, 255);
		double sa = 150 / 255.0, da = 100 / 255.0, oa = sa + da * (1 - sa);
		double er = (200 * sa + 40 * da * (1 - sa)) / oa, eb = (0 * sa + 120 * da * (1 - sa)) / oa;
		CHECK(std::fabs(ch(dst[0], 24) - oa * 255) <= 1 && std::fabs(ch(dst[0], 16) - er) <= 1.5 && std::fabs(ch(dst[0], 0) - eb) <= 1.5, "blend dua alpha sebagian = referensi float");
	}
	{   // opacity layer 0 -> tak berubah; 128 -> separuh
		uint32_t dst[1] = { px(255, 0, 0, 0) }, src[1] = { px(255, 255, 255, 255) };
		pbd::blendOver(dst, 1, 1, src, 1, 1, 0, 0, 0);
		CHECK(dst[0] == px(255, 0, 0, 0), "opacity 0 tidak mengubah kanvas");
		pbd::blendOver(dst, 1, 1, src, 1, 1, 0, 0, 128);
		CHECK(std::abs(ch(dst[0], 16) - 128) <= 1, "opacity 128 ~ separuh");
	}
	{   // pemotongan di tepi kanvas (left/top negatif & melewati batas) tidak menulis di luar
		std::vector<uint32_t> dst(4 * 4, 0), src(3 * 3, px(255, 1, 2, 3));
		pbd::blendOver(dst.data(), 4, 4, src.data(), 3, 3, -2, -2, 255);
		pbd::blendOver(dst.data(), 4, 4, src.data(), 3, 3, 3, 3, 255);
		int n = 0; for (auto v : dst) n += v != 0;
		CHECK(n == 2 && dst[0] != 0 && dst[15] != 0, "pemotongan tepi benar (2 piksel tertulis)");
	}
	// --- ketahanan: setiap potongan prefiks & mutasi acak tidak boleh crash (ASan/UBSan aktif)
	{
		int okc = 0, badc = 0;
		for (size_t n = 0; n <= d.size(); n++) { int w, h; std::vector<pbd::Layer> l; std::string e; (pbd::parse(d.data(), n, w, h, l, e) ? okc : badc)++; }
		CHECK(badc > 0 && okc >= 1, "semua prefiks berkas diproses tanpa crash");
		srand(1234); int cnt = 0;
		for (int it = 0; it < 20000; it++) {
			std::vector<uint8_t> m = d; int k = 1 + rand() % 4;
			while (k--) m[8 + rand() % (m.size() - 8)] = (uint8_t)rand();
			int w, h; std::vector<pbd::Layer> l; std::string e; pbd::parse(m.data(), m.size(), w, h, l, e); cnt++;
		}
		CHECK(cnt == 20000, "20000 mutasi acak tanpa crash");
	}
	printf(fails ? "\n%d GAGAL\n" : "\nSEMUA LOLOS\n", fails);
	return fails != 0;
}
