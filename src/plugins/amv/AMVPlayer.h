#pragma once
// [k2-S55] Urai frame berikutnya di latar selagi game menggambar frame sekarang. Skrip memilih frame menurut
// waktu dan bisa melompat, jadi lompatan diperkirakan dari yang terakhir; meleset sampai 2 frame masih dipakai.
// Hanya thread utama yang memanggil kelas ini; fungsi baca juga hanya dipanggil di thread utama.
#include "AMVDecoder.h"
#include "K2Pool.h"
#include <cstdlib>
#include <thread>
#include <utility>
namespace amv {
// pool sendiri: kalau memakai pool gambar engine, gambar di thread utama jatuh ke satu inti selama kita mengurai
inline k2pool::Pool &pool() { static k2pool::Pool *p = new k2pool::Pool(3); return *p; }

class Player {
	std::thread worker;
	std::vector<uint8_t> packet, aheadPacket;
	Frame image, back;
	int aheadIndex = -1, lastWanted = -1;
	bool aheadOk = false;
	bool run(const std::vector<uint8_t> &p, Frame &f) {
		try { return decoder.decode(p.data(), p.size(), f, 4, [](int n, const std::function<void(int)> &fn) { pool().run(n, fn); }); }
		catch (...) { return false; }
	}
	void wait() { if (worker.joinable()) worker.join(); }
public:
	Decoder decoder;
	bool hit = false;   // frame terakhir sudah siap dari latar
	~Player() { wait(); }
	void reset() { wait(); aheadIndex = lastWanted = -1; aheadOk = false; }
	const Frame &frame() const { return image; }
	// wanted harus 0..count-1. read(n, vector&) mengisi isi frame n. Hasil: nomor frame yang ada di frame(), -1 = gagal.
	template <class Read> int show(int wanted, int count, bool loop, Read read) {
		wait();
		int used = wanted;
		hit = aheadOk && std::abs(aheadIndex - wanted) <= 2;
		if (hit) { std::swap(image, back); used = aheadIndex; }
		else if (!read(wanted, packet) || !run(packet, image)) { aheadOk = false; return -1; }
		aheadOk = false;
		int stride = lastWanted >= 0 ? wanted - lastWanted : 1;
		if (stride < 1 || stride > 6) stride = 1;
		lastWanted = wanted;
		int next = used + stride;
		if (next >= count) next = loop ? next % count : count - 1;
		if (next != used && read(next, aheadPacket)) {
			aheadIndex = next;
			try { worker = std::thread([this] { aheadOk = run(aheadPacket, back); }); }
			catch (...) {}   // tanpa thread: urai langsung saat diminta
		}
		return used;
	}
};
}
