#pragma once
// [k2-S48] Thread pool untuk TVPExecThreadTask. Build Android tidak memakai -fopenmp, sehingga "#pragma omp
// parallel for" diabaikan dan semua penggambaran yang dibagi per pita berjalan berurutan di satu inti.
#include <algorithm>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
namespace k2pool {
class Pool {
	std::mutex m, entry;      // entry: hanya satu pekerjaan sekaligus
	std::condition_variable wake, done;
	const std::function<void(int)> *fn = nullptr;
	int next = 0, total = 0, pending = 0;
	std::exception_ptr error;
	int workers = 0;
	static bool &inside() { static thread_local bool b = false; return b; }

	// ambil dan jalankan tugas sampai habis; dipanggil dengan m terkunci
	void drain(std::unique_lock<std::mutex> &lock) {
		while (next < total) {
			int i = next++;
			const std::function<void(int)> *f = fn;
			lock.unlock();
			try { (*f)(i); }
			catch (...) { std::lock_guard<std::mutex> g(m); if (!error) error = std::current_exception(); }
			lock.lock();
			if (--pending == 0) done.notify_all();
		}
	}
	void loop() {
		inside() = true;
		std::unique_lock<std::mutex> lock(m);
		for (;;) {
			wake.wait(lock, [this] { return next < total; });
			drain(lock);
		}
	}
public:
	explicit Pool(int n) {
		for (; workers < n; workers++) {
			try { std::thread([this] { loop(); }).detach(); }
			catch (...) { break; }
		}
	}
	void run(int n, const std::function<void(int)> &f) {
		std::unique_lock<std::mutex> only(entry, std::defer_lock);
		// bersarang atau dipakai thread lain: kerjakan sendiri (aman, tanpa saling tunggu)
		if (n <= 1 || !workers || inside() || !only.try_lock()) { for (int i = 0; i < n; i++) f(i); return; }
		inside() = true;
		std::exception_ptr e;
		{
			std::unique_lock<std::mutex> lock(m);
			fn = &f; next = 0; total = pending = n; error = nullptr;
			wake.notify_all();
			drain(lock);
			done.wait(lock, [this] { return pending == 0; });
			total = next = 0; fn = nullptr; e = error; error = nullptr;
		}
		inside() = false;
		if (e) std::rethrow_exception(e);
	}
};
// sengaja tidak dihancurkan: thread pekerja hidup sampai proses berakhir
inline Pool &global() {
	static Pool *p = new Pool(std::max(0, std::min((int)std::thread::hardware_concurrency(), 8) - 1));
	return *p;
}
}
