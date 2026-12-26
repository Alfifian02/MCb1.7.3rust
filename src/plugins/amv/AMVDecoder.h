#pragma once
// [k2-S51] Dekoder AlphaMovie (.amv, magic "AJPM"). Dipelajari dari berkas asli game; tiap frame berdiri sendiri.
// Berkas: [0]"AJPM" [12]panjang header [20]jumlah frame [24]skala [28]laju [32]lebar u16 [34]tinggi u16 [36]tipe
//         [40]tabel kuantisasi 64 byte (urutan baris): terang, warna, dan (tipe 1 saja) alpha; lalu "FRAM" u32 panjang + isi.
// Isi frame: u32 nomor, u16 x,y,w,h, lalu bit Huffman tabel standar JPEG (tanpa marker/byte stuffing).
//   tipe 2 (header 168): sebelum bit ada u32 panjang + zlib(alpha w*h); MCU 16x16 = Cb, Cr, Y Y Y Y
//   tipe 1 (header 232): MCU = Cb, Cr, Y Y Y Y, A A A A
// Cb dan Cr berbagi SATU prediktor DC; Y dan A juga berbagi satu.
#include <zlib.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
namespace amv {
inline uint32_t u32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
inline int u16(const uint8_t *p) { return p[0] | (p[1] << 8); }

struct Header { uint32_t frames, scale, rate; int width, height, type, size; uint8_t q[3][64]; };
enum { HEADER_MIN = 168, HEADER_MAX = 232 };
// p harus berisi sedikitnya len byte; len >= panjang header berkas
inline bool parseHeader(const uint8_t *p, size_t len, Header &h) {
	if (len < HEADER_MIN || memcmp(p, "AJPM", 4)) return false;
	h.size = (int)u32(p + 12); h.type = (int)u32(p + 36);
	if (!((h.type == 2 && h.size == 168) || (h.type == 1 && h.size == 232)) || len < (size_t)h.size) return false;
	h.frames = u32(p + 20); h.scale = u32(p + 24); h.rate = u32(p + 28);
	h.width = u16(p + 32); h.height = u16(p + 34);
	for (int t = 0; t < (h.type == 1 ? 3 : 2); t++) memcpy(h.q[t], p + 40 + 64 * t, 64);
	return h.width > 0 && h.height > 0 && h.width <= 8192 && h.height <= 8192 && h.scale && h.rate;
}

struct Huff {
	std::vector<uint16_t> lut;   // indeks 16 bit -> (panjang kode << 8) | simbol
	Huff(const uint8_t *counts, const uint8_t *vals) : lut(65536, 0) {
		unsigned code = 0; int k = 0;
		for (int len = 1; len <= 16; len++, code <<= 1)
			for (int i = 0; i < counts[len - 1]; i++, k++, code++)
				for (unsigned j = code << (16 - len); j < (code + 1) << (16 - len); j++) lut[j] = (uint16_t)((len << 8) | vals[k]);
	}
};
// Tabel standar JPEG (ITU T.81 lampiran K.3)
struct Tables {
	Huff dcY, dcC, acY, acC;
	static const uint8_t *nDcY() { static const uint8_t t[16] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 }; return t; }
	static const uint8_t *nDcC() { static const uint8_t t[16] = { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0 }; return t; }
	static const uint8_t *vDc() { static const uint8_t t[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 }; return t; }
	static const uint8_t *nAcY() { static const uint8_t t[16] = { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7d }; return t; }
	static const uint8_t *nAcC() { static const uint8_t t[16] = { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77 }; return t; }
	static const uint8_t *vAcY();
	static const uint8_t *vAcC();
	Tables() : dcY(nDcY(), vDc()), dcC(nDcC(), vDc()), acY(nAcY(), vAcY()), acC(nAcC(), vAcC()) {}
};
#include "AMVTables.inc"

struct Bits {
	const uint8_t *p, *end; uint64_t acc; int n; size_t over;
	Bits(const uint8_t *s, size_t len) : p(s), end(s + len), acc(0), n(0), over(0) {}
	void fill() { while (n <= 56) { uint8_t b = 0; if (p < end) b = *p++; else over++; acc |= (uint64_t)b << (56 - n); n += 8; } }
	int sym(const Huff &h) {
		if (n < 32) fill();
		uint16_t e = h.lut[(size_t)(acc >> 48)];
		int len = e >> 8; if (!len) return -1;
		acc <<= len; n -= len; return e & 255;
	}
	int value(int c) {   // bit tambahan bertanda ala JPEG
		if (!c) return 0;
		if (n < c) fill();
		int v = (int)(acc >> (64 - c)); acc <<= c; n -= c;
		return (v >> (c - 1)) ? v : v - (1 << c) + 1;
	}
};
inline const uint8_t *zigzag() {
	static const uint8_t z[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
		35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
	return z;
}
// IDCT AAN (float). Koefisien sudah dikali kuantisasi dan faktor skala AAN.
inline void idct(float *b, float *out, int stride) {
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < 8; i++) {
			const int s = pass ? 1 : 8;
			float *in = b + (pass ? i * 8 : i);
			float t0 = in[0], t1 = in[2 * s], t2 = in[4 * s], t3 = in[6 * s];
			float a = t0 + t2, c = t0 - t2, d = t1 + t3, e = (t1 - t3) * 1.414213562f - d;
			t0 = a + d; t3 = a - d; t1 = c + e; t2 = c - e;
			float t4 = in[s], t5 = in[3 * s], t6 = in[5 * s], t7 = in[7 * s];
			float z13 = t6 + t5, z10 = t6 - t5, z11 = t4 + t7, z12 = t4 - t7;
			t7 = z11 + z13; float x = (z11 - z13) * 1.414213562f, z5 = (z10 + z12) * 1.847759065f;
			float y = 1.082392200f * z12 - z5, w = -2.613125930f * z10 + z5;
			t6 = w - t7; t5 = x - t6; t4 = y + t5;
			float r[8] = { t0 + t7, t1 + t6, t2 + t5, t3 - t4, t3 + t4, t2 - t5, t1 - t6, t0 - t7 };
			if (!pass) for (int k = 0; k < 8; k++) in[k * 8] = r[k];
			else for (int k = 0; k < 8; k++) out[i * stride + k] = r[k];
		}
	}
}
inline uint8_t clamp(float v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)(v + 0.5f); }

struct Frame { int x, y, w, h; std::vector<uint8_t> rgba; };   // [k2-S58] urutan byte layer engine: R,G,B,A
class Decoder {
	std::vector<int16_t> coef;   // blok x 64
	std::vector<uint8_t> alpha, flat;   // flat: blok hanya berisi DC
	float scaled[3][64];
public:
	Header header;
	bool init(const uint8_t *h, size_t len) {
		if (!parseHeader(h, len, header)) return false;
		float s[8] = { 1.0f, 1.387039845f, 1.306562965f, 1.175875602f, 1.0f, 0.785694958f, 0.541196100f, 0.275899379f };
		for (int t = 0; t < (header.type == 1 ? 3 : 2); t++) for (int i = 0; i < 64; i++) scaled[t][i] = header.q[t][i] * s[i / 8] * s[i % 8] / 8;
		return true;
	}
	// payload = isi blok FRAM. run(n, f) menjalankan f(0..n-1), boleh paralel. false = data tidak sah.
	template <class Run> bool decode(const uint8_t *d, size_t len, Frame &f, int threads, Run run) {
		static const Tables T;
		const bool inStream = header.type == 1;
		const size_t head = inStream ? 12 : 16;
		const size_t per = inStream ? 10 : 6;   // blok per MCU
		if (len < head) return false;
		f.x = u16(d + 4); f.y = u16(d + 6); f.w = u16(d + 8); f.h = u16(d + 10);
		const uint32_t an = inStream ? 0 : u32(d + 12);
		if (!f.w || !f.h || f.w > 8192 || f.h > 8192 || (f.w & 15) || (f.h & 15) || an > len - head) return false;
		const size_t px = (size_t)f.w * f.h;
		alpha.resize(px);
		if (!inStream) {
			uLongf got = (uLongf)px;
			if (uncompress(alpha.data(), &got, d + 16, an) != Z_OK || got != px) return false;
		}
		const int mw = f.w / 16, mh = f.h / 16;
		const size_t blocks = (size_t)mw * mh * per;
		coef.assign(blocks * 64, 0); flat.assign(blocks, 1);
		Bits bs(d + head + an, len - head - an);
		int pred[2] = { 0, 0 };
		for (size_t b = 0; b < blocks; b++) {
			const int chroma = b % per < 2;
			int16_t *c = &coef[b * 64];
			int cat = bs.sym(chroma ? T.dcC : T.dcY);
			if (cat < 0 || cat > 15) return false;
			pred[chroma] += bs.value(cat); c[0] = (int16_t)pred[chroma];
			for (int k = 1; k < 64; k++) {
				int s = bs.sym(chroma ? T.acC : T.acY);
				if (s < 0) return false;
				if (!s) break;
				if (s == 0xF0) { k += 15; continue; }
				k += s >> 4;
				if (k > 63) return false;
				c[zigzag()[k]] = (int16_t)bs.value(s & 15); flat[b] = 0;
			}
			if (bs.over > 16) return false;   // data habis sebelum waktunya
		}
		f.rgba.resize(px * 4);
		const int tasks = std::max(1, std::min(threads * 3, mh));
		run(tasks, [&](int t) {
			float tmp[64], cb[64], cr[64], luma[256], aplane[256];
			for (int my = mh * t / tasks; my < mh * (t + 1) / tasks; my++) for (int mx = 0; mx < mw; mx++) {
				const size_t first = ((size_t)my * mw + mx) * per;
				uint8_t *corner = &f.rgba[((size_t)my * 16 * f.w + mx * 16) * 4];
				const uint8_t *za = inStream ? nullptr : &alpha[(size_t)my * 16 * f.w + mx * 16];
				// [k2-S55] MCU polos (latar kosong/hitam, sebagian besar layar): satu warna, tanpa IDCT
				bool plain = true;
				for (size_t i = 0; i < per && plain; i++) {
					const int16_t *c = &coef[(first + i) * 64];
					// blok terang/alpha juga harus sama nilainya satu sama lain
					plain = flat[first + i] && (i < 3 || (i >= 6 ? i == 6 || c[0] == coef[(first + 6) * 64] : c[0] == coef[(first + 2) * 64]));
				}
				if (plain) {
					const float Y = coef[(first + 2) * 64] * scaled[0][0] + 128;
					const float u = coef[first * 64] * scaled[1][0], v = coef[(first + 1) * 64] * scaled[1][0];
					const uint32_t rgb = clamp(Y + 1.402f * v) | (clamp(Y - 0.344136f * u - 0.714136f * v) << 8) | ((uint32_t)clamp(Y + 1.772f * u) << 16);   // [k2-S58]
					const uint32_t a = inStream ? clamp(coef[(first + 6) * 64] * scaled[2][0] + 128) : 0;
					for (int y = 0; y < 16; y++) {
						uint32_t row[16];
						for (int x = 0; x < 16; x++) row[x] = rgb | ((inStream ? a : (uint32_t)za[(size_t)y * f.w + x]) << 24);
						memcpy(corner + (size_t)y * f.w * 4, row, sizeof(row));
					}
					continue;
				}
				for (int i = 0; i < (int)per; i++) {
					const int16_t *c = &coef[(first + i) * 64];
					const float *q = scaled[i < 2 ? 1 : i < 6 ? 0 : 2];
					float *o = i == 0 ? cb : i == 1 ? cr : (i < 6 ? luma : aplane) + (((i - 2) & 3) / 2) * 128 + ((i - 2) & 1) * 8;
					const int stride = i < 2 ? 8 : 16;
					if (flat[first + i]) {
						const float v = c[0] * q[0];
						for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) o[y * stride + x] = v;
					} else {
						for (int k = 0; k < 64; k++) tmp[k] = c[k] * q[k];
						idct(tmp, o, stride);
					}
				}
				float rc[16], gc[16], bc[16];
				for (int y = 0; y < 16; y++) {
					if (!(y & 1)) for (int x = 0; x < 16; x++) {   // warna 4:2:0: hitung sekali per dua baris
						const float u = cb[(y / 2) * 8 + x / 2], v = cr[(y / 2) * 8 + x / 2];
						rc[x] = 1.402f * v + 128.5f; gc[x] = -0.344136f * u - 0.714136f * v + 128.5f; bc[x] = 1.772f * u + 128.5f;
					}
					// bentuk tanpa percabangan supaya kompiler memakai SIMD (NEON di HP)
					int32_t r[16], g[16], b[16], a[16];
					for (int x = 0; x < 16; x++) {
						const float Y = luma[y * 16 + x];
						r[x] = (int32_t)std::min(std::max(Y + rc[x], 0.0f), 255.0f);
						g[x] = (int32_t)std::min(std::max(Y + gc[x], 0.0f), 255.0f);
						b[x] = (int32_t)std::min(std::max(Y + bc[x], 0.0f), 255.0f);
					}
					if (inStream) for (int x = 0; x < 16; x++) a[x] = (int32_t)std::min(std::max(aplane[y * 16 + x] + 128.5f, 0.0f), 255.0f);
					else for (int x = 0; x < 16; x++) a[x] = za[(size_t)y * f.w + x];
					uint32_t row[16];
					for (int x = 0; x < 16; x++) row[x] = (uint32_t)r[x] | ((uint32_t)g[x] << 8) | ((uint32_t)b[x] << 16) | ((uint32_t)a[x] << 24);
					memcpy(corner + (size_t)y * f.w * 4, row, sizeof(row));
				}
			}
		});
		return true;
	}
};
}
