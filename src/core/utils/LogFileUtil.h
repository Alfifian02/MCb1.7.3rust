// LogFileUtil.h -- logika berkas log yang murni (std/stdio), dipisah dari engine agar bisa diuji di host
// (tests/tjs_host/logfile_test.sh). Dipakai oleh tTVPLogStreamHolder di DebugIntf.cpp.
#ifndef TVP_LOGFILEUTIL_H
#define TVP_LOGFILEUTIL_H
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include <sys/stat.h>

#define TVP_LOG_BUILD_TAG "log-v2 (selalu ke berkas, fallback, rotasi, logcat)"

namespace tvplog {

// ukuran berkas dalam byte; -1 bila tidak ada
inline long long fileSize(const std::string &path) {
	struct stat st;
	if (stat(path.c_str(), &st) != 0) return -1;
	return (long long)st.st_size;
}

// Bila berkas melebihi maxBytes: pindahkan ke "<path>.old" (menimpa .old lama) agar berkas baru kecil.
inline bool rotateIfLarge(const std::string &path, long long maxBytes) {
	long long sz = fileSize(path);
	if (sz < 0 || sz <= maxBytes) return false;
	std::string old = path + ".old";
	std::remove(old.c_str());
	return std::rename(path.c_str(), old.c_str()) == 0;
}

// Buka berkas log: coba tiap kandidat berurutan, pertama yang berhasil dipakai.
// mode "ab" (tambah) -> rotasi dulu bila terlalu besar; mode "wb" (kosongkan) -> tanpa rotasi.
// used (opsional) menerima indeks kandidat yang berhasil; -1 bila semua gagal.
inline FILE *openLog(const std::vector<std::string> &candidates, const char *mode, long long maxBytes, int *used = nullptr) {
	if (used) *used = -1;
	for (size_t k = 0; k < candidates.size(); k++) {
		if (candidates[k].empty()) continue;
		if (mode[0] == 'a') rotateIfLarge(candidates[k], maxBytes);
		FILE *f = std::fopen(candidates[k].c_str(), mode);
		if (f) { if (used) *used = (int)k; return f; }
	}
	return nullptr;
}

// "YYYY-MM-DD HH:MM:SS" waktu lokal (pengganti "%#c" yang menghasilkan teks kosong di Android)
inline std::string timestamp(time_t t = 0) {
	if (t == 0) t = std::time(nullptr);
	struct tm tmv;
#if defined(_WIN32)
	localtime_s(&tmv, &t);
#else
	localtime_r(&t, &tmv);
#endif
	char buf[40];
	if (std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tmv) == 0) return std::string();
	return buf;
}

// Batasi panjang baris untuk logcat (batas per entri ~4 KB), potong di batas karakter UTF-8.
inline std::string clipForLogcat(const std::string &s, size_t maxBytes = 3500) {
	if (s.size() <= maxBytes) return s;
	size_t n = maxBytes;
	while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n--;   // jangan potong di tengah karakter
	return s.substr(0, n) + "...";
}

} // namespace tvplog
#endif
