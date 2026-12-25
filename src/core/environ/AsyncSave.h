#pragma once
// [k2-S45] Penulisan berkas savedata di thread latar (penulisan sinkron menahan 85-260ms tiap baris dialog).
// Aman terhadap penghentian paksa: tulis ke berkas sementara lalu rename (berkas lama utuh sampai yang baru lengkap).
// Siapa pun yang membaca/memeriksa/menghapus berkas wajib memanggil wait(path) lebih dulu.
#include <string>
#ifdef _WIN32
namespace k2async {
inline bool write(const std::string &, const void *, size_t) { return false; }
inline void wait(const char * = nullptr) {}
inline void waitDir(const char *) {}
}
#else
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include <unistd.h>
namespace k2async {
struct Job { std::string path; std::vector<char> data; };
struct State {
	std::mutex m;
	std::condition_variable cv;
	std::deque<Job> q;      // depan = sedang/akan ditulis; dihapus setelah selesai
	bool started = false, broken = false;
};
// sengaja tidak pernah dihancurkan: thread penulis masih boleh hidup saat exit()
inline State &st() { static State *s = new State(); return *s; }

inline bool writeAtomic(const Job &j) {
	std::string tmp = j.path + ".k2tmp";
	FILE *fp = fopen(tmp.c_str(), "wb");
	if (!fp) return false;
	bool ok = j.data.empty() || fwrite(&j.data[0], 1, j.data.size(), fp) == j.data.size();
	if (fclose(fp) != 0) ok = false;
	if (ok && rename(tmp.c_str(), j.path.c_str()) != 0) ok = false;
	if (!ok) remove(tmp.c_str());
	return ok;
}

inline void worker() {
	State &s = st();
	std::unique_lock<std::mutex> lock(s.m);
	for (;;) {
		s.cv.wait(lock, [&] { return !s.q.empty(); });
		Job &j = s.q.front();   // referensi deque tetap sah saat push_back
		lock.unlock();
		bool ok = writeAtomic(j);
		if (!ok) ok = writeAtomic(j);   // sekali coba ulang
		lock.lock();
		if (!ok) { s.broken = true; fprintf(stderr, "k2async: gagal menulis %s\n", j.path.c_str()); }
		s.q.pop_front();
		s.cv.notify_all();
	}
}

// true = sudah diantrekan; false = pemanggil harus menulis sendiri secara sinkron
inline bool write(const std::string &path, const void *data, size_t size) {
	if (path.find("/savedata/") == std::string::npos) return false;
	std::string dir = path.substr(0, path.rfind('/'));
	if (access(dir.c_str(), W_OK) != 0) return false;   // mis. kartu SD yang hanya bisa lewat SAF
	State &s = st();
	std::lock_guard<std::mutex> lock(s.m);
	if (s.broken) return false;   // pernah gagal: kembali ke cara lama agar galat terlihat
	const char *p = static_cast<const char *>(data);
	s.q.push_back(Job{ path, std::vector<char>(p, p + size) });
	if (!s.started) { s.started = true; std::thread(worker).detach(); }
	s.cv.notify_all();
	return true;
}

// tunggu tulisan tertunda: satu berkas (nullptr = semuanya), atau dengan dir=true semua berkas di dalam folder
inline void waitFor(const char *path, bool dir) {
	State &s = st();
	std::unique_lock<std::mutex> lock(s.m);
	std::string p = path ? path : "";
	while (!p.empty() && p[p.size() - 1] == '/') p.erase(p.size() - 1);
	s.cv.wait(lock, [&] {
		for (const Job &j : s.q)
			if (!path || j.path == p || (dir && j.path.compare(0, p.size() + 1, p + "/") == 0)) return false;
		return true;
	});
}
inline void wait(const char *path = nullptr) { waitFor(path, false); }
inline void waitDir(const char *path) { waitFor(path, true); }
}
#endif
