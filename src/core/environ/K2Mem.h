#pragma once
// [k2-S65] SEMENTARA: rincian RSS+swap proses menurut jenis pemetaan (/proc/self/smaps), isi heap malloc,
// dan percobaan mallopt(M_PURGE): kalau RSS turun, memori itu sudah bebas tetapi belum dikembalikan ke Android.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <malloc.h>
#include <dlfcn.h>
namespace k2mem {
enum Grup { MALLOC, JAVA, GPU, KODE, TUMPUKAN, BERKAS, ANON, NGRUP };
inline Grup grup(const char *n) {
	auto ada = [n](const char *s) { return strstr(n, s) != nullptr; };
	if (ada("scudo") || ada("libc_malloc") || ada("[heap]") || ada("GWP-ASan")) return MALLOC;
	if (ada("dalvik")) return JAVA;
	if (ada("kgsl") || ada("mali") || ada("/dev/dri") || ada("gralloc") || ada("dmabuf") || ada("/dev/ion")) return GPU;
	if (ada(".so") || ada(".apk") || ada(".dex") || ada(".oat") || ada(".odex") || ada(".vdex") || ada(".art") || ada(".jar")) return KODE;
	if (ada("stack")) return TUMPUKAN;
	if (n[0] == '/') return BERKAS;
	return ANON;
}
// kB per grup; mengembalikan total
inline long baca(long (&kb)[NGRUP]) {
	for (long &v : kb) v = 0;
	FILE *f = fopen("/proc/self/smaps", "r");
	if (!f) return 0;
	char line[512];
	Grup g = ANON;
	long total = 0;
	while (fgets(line, sizeof(line), f)) {
		char *sp = strchr(line, ' ');
		if (sp && sp > line && sp[-1] != ':') {   // baris judul: "awal-akhir izin offset dev inode [nama]"
			int off = 0;
			sscanf(line, "%*s %*s %*s %*s %*s %n", &off);
			g = grup(off ? line + off : "");
		} else if (!strncmp(line, "Rss:", 4) || !strncmp(line, "Swap:", 5)) {
			long v = strtol(strchr(line, ':') + 1, nullptr, 10);
			kb[g] += v; total += v;
		}
	}
	fclose(f);
	return total;
}
inline std::string rinci() {
	const auto t0 = std::chrono::steady_clock::now();
	long kb[NGRUP];
	const long total = baca(kb);
	if (!total) return "[k2mem] rinci: smaps tidak terbaca";
	static const char *nama[NGRUP] = { "malloc", "java", "gpu", "kode", "tumpukan", "berkas", "anonLain" };
	std::string s = "[k2mem] rinci(MB) total=" + std::to_string(total / 1024);
	for (int i = 0; i < NGRUP; i++) s += std::string(" ") + nama[i] + "=" + std::to_string(kb[i] / 1024);
	const auto mi = mallinfo();
	s += " | heap dipakai=" + std::to_string((size_t)mi.uordblks >> 20) + " bebas=" + std::to_string((size_t)mi.fordblks >> 20);
	// mallopt(M_PURGE) baru ada di Android 9; dicari saat jalan supaya tetap bisa dipasang di versi lama
	typedef int (*mallopt_t)(int, int);
	mallopt_t fn = (mallopt_t)dlsym(RTLD_DEFAULT, "mallopt");
	if (fn) {
		const int ok = fn(-101 /* M_PURGE */, 0);
		long kb2[NGRUP];
		const long sesudah = baca(kb2);
		s += " | purge=" + std::to_string(ok) + " total " + std::to_string(total / 1024) + ">" + std::to_string(sesudah / 1024) +
			" malloc " + std::to_string(kb[MALLOC] / 1024) + ">" + std::to_string(kb2[MALLOC] / 1024);
	}
	s += " | urai=" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()) + "ms";
	return s;
}
}
