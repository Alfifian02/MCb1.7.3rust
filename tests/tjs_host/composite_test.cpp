// Uji motion::compositePixel (tujuan beralpha) terhadap PIL Image.alpha_composite. Menulis pasangan acak ke berkas biner.
#include "../../src/plugins/motion/MotionRender.h"
#include <cstdio>
int main(int argc, char **argv) {
	const size_t N = 400000; unsigned s = 12345;
	auto rnd = [&]() { s = s * 1664525u + 1013904223u; return (s >> 16) & 0xFF; };
	std::vector<uint8_t> src(N * 4), dst(N * 4), out;
	for (size_t i = 0; i < N * 4; i++) { src[i] = (uint8_t)rnd(); dst[i] = (uint8_t)rnd(); }
	// sebagian dipaksa kasus tepi: alfa 0 / 255
	for (size_t i = 0; i < N; i += 7) { src[i*4+3] = 0; dst[i*4+3] = (uint8_t)rnd(); }
	for (size_t i = 3; i < N; i += 11) { src[i*4+3] = 255; }
	for (size_t i = 5; i < N; i += 13) { dst[i*4+3] = 0; }
	for (size_t i = 6; i < N; i += 17) { dst[i*4+3] = 255; }
	out = dst;
	for (size_t i = 0; i < N; i++) motion::compositePixel(&out[i*4], src[i*4], src[i*4+1], src[i*4+2], src[i*4+3]);   // BGRA
	FILE *f = fopen(argv[1], "wb"); fwrite(src.data(), 1, src.size(), f); fwrite(dst.data(), 1, dst.size(), f); fwrite(out.data(), 1, out.size(), f); fclose(f);
	printf("%zu pasangan ditulis\n", N); return 0;
}
