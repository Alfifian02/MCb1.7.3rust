// Uji golden kode produksi MotionRender.h (Scene + blitIcon): parse .mtn, evaluasi pada beberapa waktu, rasterisasi ke kanvas
// BGRA buram, tulis RGB mentah. Perbandingan numerik terhadap renderer Python dilakukan motion_compare.py.
// S19: sebelumnya berkas ini membawa salinan rasterizer sendiri; kini memakai src/plugins/motion/MotionRender.h.
#include "../../src/plugins/motion/MotionRender.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <chrono>

int main(int argc, char **argv) {
	if (argc < 5) { fprintf(stderr, "pakai: motion_test BERKAS.mtn OBJEK LABEL OUTDIR t1 t2 ...\n"); return 2; }
	std::ifstream f(argv[1], std::ios::binary);
	std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	auto t0 = std::chrono::steady_clock::now();
	std::shared_ptr<motion::Scene> sc(new motion::Scene());
	if (!sc->file.load(d.data(), d.size())) { printf("GAGAL parse: %s\n", sc->file.error().c_str()); return 1; }
	if (!sc->init()) { printf("GAGAL init Scene (bukan berkas motion)\n"); return 1; }
	double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	printf("parse %zu byte dalam %.1f ms\n", d.size(), ms);
	int W = sc->W, H = sc->H;
	printf("canvas %dx%d, %zu ikon, objek bawaan '%s'\n", W, H, sc->icons.size(), sc->defaultChara().c_str());

	motion::Playback pb;
	if (!pb.select(sc, argv[2], argv[3])) { printf("GAGAL: motion %s/%s tidak ada\n", argv[2], argv[3]); return 1; }
	for (int a = 5; a < argc; a++) {
		double t = atof(argv[a]);
		pb.t = t; pb.finished = false;   // uji memakai waktu mentah (tanpa penahanan akhir)
		motion::Mat origin = {{1, 0, W / 2.0}, {0, 1, H / 2.0}};
		std::vector<uint8_t> canvas((size_t)W * H * 4);
		for (size_t k = 0; k < canvas.size(); k += 4) { canvas[k] = canvas[k+1] = canvas[k+2] = 0; canvas[k+3] = 255; }   // BGRA, hitam buram
		size_t st[3] = {0, 0, 0}; std::string err;
		auto c0 = std::chrono::steady_clock::now();
		motion::renderPlayback(pb, origin, canvas.data(), W, H, (ptrdiff_t)W * 4, st, &err);
		double rms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - c0).count();
		if (st[1]) { printf("ikon gagal: %s\n", err.c_str()); return 1; }
		char path[512]; snprintf(path, sizeof path, "%s/t_%g.raw", argv[4], t);
		std::vector<uint8_t> rgb((size_t)W * H * 3);
		for (size_t k = 0; k < (size_t)W * H; k++) { rgb[k*3] = canvas[k*4]; rgb[k*3+1] = canvas[k*4+1]; rgb[k*3+2] = canvas[k*4+2];   /* [k2-S20] kanvas berurutan R,G,B,A (lihat Scene::icon) */ }
		FILE *o = fopen(path, "wb"); fwrite(rgb.data(), 1, rgb.size(), o); fclose(o);
		{   // jalur cache glue (render ke buffer transparan lalu composite di atas kanvas) harus sama dengan render langsung
			std::vector<uint8_t> tr((size_t)W * H * 4, 0), over((size_t)W * H * 4);
			for (size_t k = 0; k < over.size(); k += 4) { over[k] = over[k+1] = over[k+2] = 0; over[k+3] = 255; }
			size_t st2[3]; std::string e2;
			motion::renderPlayback(pb, origin, tr.data(), W, H, (ptrdiff_t)W * 4, st2, &e2);
			for (size_t k = 0; k < (size_t)W * H; k++) if (tr[k*4+3]) motion::compositePixel(&over[k*4], tr[k*4], tr[k*4+1], tr[k*4+2], tr[k*4+3]);
			int mx = 0; size_t big = 0;
			for (size_t k = 0; k < over.size(); k++) { int d = abs((int)over[k] - (int)canvas[k]); if (d > mx) mx = d; if (d > 2) big++; }
			printf("   jalur cache vs langsung: selisih maks %d, piksel selisih>2: %zu\n", mx, big);
		}
		printf("t=%g: %zu perintah gambar, %zu piksel tertulis, %.1f ms -> %s\n", t, st[0], st[2], rms, path);
	}
	return 0;
}
