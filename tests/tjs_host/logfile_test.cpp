// Uji LogFileUtil.h: fallback lokasi, rotasi, mode append/clear, format waktu, pemotongan logcat.
#include "../../src/core/utils/LogFileUtil.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>
#include <sys/stat.h>
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("GAGAL: %s\n", msg); fails++; } else printf("ok    : %s\n", msg); } while (0)
static std::string slurp(const std::string &p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void put(const std::string &p, size_t n, char c) { std::ofstream f(p, std::ios::binary); f << std::string(n, c); }

int main(int, char **argv) {
	std::string dir = argv[1];                       // direktori kerja sementara (sudah ada)
	std::string good = dir + "/a.log", good2 = dir + "/b.log", missing = dir + "/tidak_ada/sub/x.log";
	// 1) kandidat pertama gagal (direktori tidak ada) -> pakai kandidat kedua
	int used = -2; FILE *f = tvplog::openLog({ missing, good }, "ab", 1 << 20, &used);
	CHECK(f && used == 1, "kandidat pertama gagal -> memakai kandidat kedua (cadangan)");
	if (f) { fputs("halo", f); fclose(f); }
	// 2) append tidak mengosongkan
	f = tvplog::openLog({ good }, "ab", 1 << 20, &used); fputs("+dua", f); fclose(f);
	CHECK(slurp(good) == "halo+dua", "mode ab menambah tanpa menghapus isi lama");
	// 3) semua kandidat gagal -> nullptr, used = -1
	f = tvplog::openLog({ missing, dir + "/nope/y.log" }, "ab", 1 << 20, &used);
	CHECK(f == nullptr && used == -1, "semua kandidat gagal -> nullptr dan used = -1");
	// 4) rotasi: berkas > batas dipindah ke .old, berkas baru kosong
	put(good2, 5000, 'x');
	f = tvplog::openLog({ good2 }, "ab", 1000, &used); fclose(f);
	CHECK(tvplog::fileSize(good2) == 0 && tvplog::fileSize(good2 + ".old") == 5000, "rotasi: .old berisi isi lama (5000 B), berkas baru kosong");
	// 5) rotasi kedua menimpa .old lama
	put(good2, 3000, 'y');
	f = tvplog::openLog({ good2 }, "ab", 1000, &used); fclose(f);
	CHECK(tvplog::fileSize(good2 + ".old") == 3000 && slurp(good2 + ".old")[0] == 'y', "rotasi kedua menimpa .old (bukan menumpuk)");
	// 6) di bawah batas: tidak dirotasi
	put(good2, 500, 'z'); f = tvplog::openLog({ good2 }, "ab", 1000, &used); fclose(f);
	CHECK(tvplog::fileSize(good2) == 500, "di bawah batas tidak dirotasi");
	// 7) mode wb mengosongkan dan TIDAK merotasi
	put(good2, 5000, 'q'); f = tvplog::openLog({ good2 }, "wb", 1000, &used); fclose(f);
	CHECK(tvplog::fileSize(good2) == 0, "mode wb mengosongkan berkas");
	// 8) format waktu
	std::string ts = tvplog::timestamp();
	CHECK(std::regex_match(ts, std::regex("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}:\\d{2}")), "timestamp berformat YYYY-MM-DD HH:MM:SS");
	CHECK(tvplog::timestamp(86400 * 365) != tvplog::timestamp(86400 * 366), "timestamp mengikuti argumen waktu");
	// 9) logcat: potong tidak di tengah karakter UTF-8
	std::string s(3499, 'a'); s += "\xE3\x81\x82\xE3\x81\x82";        // dua karakter 3-byte melewati batas 3500
	std::string c = tvplog::clipForLogcat(s);
	bool validEnd = c.size() >= 3 && c.substr(c.size() - 3) == "..." && ((unsigned char)c[c.size() - 4] & 0xC0) != 0x80 && c.size() <= 3500 + 3;
	CHECK(validEnd && c.find("\xE3") == std::string::npos, "logcat: dipotong sebelum karakter UTF-8 yang terbelah");
	CHECK(tvplog::clipForLogcat("pendek") == "pendek", "logcat: baris pendek tidak diubah");
	printf(fails ? "\n%d GAGAL\n" : "\nSEMUA LOLOS\n", fails);
	return fails != 0;
}
