// MotionCore.h -- inti murni (hanya std::) untuk berkas PSB/.mtn: parser, dekoder tekstur RL, dan evaluator animasi.
// Tanpa dependensi engine, sehingga bisa diuji di host (tests/tjs_host/motion_test.sh) dan dibandingkan dengan renderer
// referensi Python (psbtools/mtnref.py). Format dijelaskan di psbtools/MTN_NOTES.md.
#ifndef TVP_MOTIONCORE_H
#define TVP_MOTIONCORE_H
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <string>
#include <algorithm>
#include <functional>
#include <vector>
#include <map>
#include <utility>

namespace psb {

struct ResRef { uint32_t index = 0; bool extra = false; };

struct Value {
	enum Type { Null, Bool, Int, Real, Str, Res, Arr, Obj } t = Null;
	bool b = false; int64_t i = 0; double d = 0; std::string s; ResRef r;
	std::vector<Value> a;
	std::vector<std::pair<std::string, Value> > o;
	const Value *get(const char *k) const { for (size_t n = 0; n < o.size(); n++) if (o[n].first == k) return &o[n].second; return nullptr; }
	bool isNum() const { return t == Int || t == Real; }
	double num(double def = 0) const { return t == Int ? (double)i : t == Real ? d : def; }
	int64_t integer(int64_t def = 0) const { return t == Int ? i : t == Real ? (int64_t)d : def; }
};

class File {
public:
	size_t bytes() const { return buf_.size(); }   // [k2-S66]
private:
	std::vector<uint8_t> buf_;
	uint32_t hdrLen_ = 0, offNames_ = 0, offStrings_ = 0, offStrData_ = 0, offChOff_ = 0, offChLen_ = 0, offChData_ = 0, offEntries_ = 0;
	uint32_t exOff_ = 0, exLen_ = 0, exData_ = 0;
	std::vector<std::string> names_, strings_;
	std::vector<uint32_t> choff_, chlen_, exoffs_, exlens_;
	bool ok_ = true;
	std::string err_;

	bool fail(const char *m) { if (ok_) { ok_ = false; err_ = m; } return false; }
	bool inRange(size_t pos, size_t n) const { return pos <= buf_.size() && n <= buf_.size() - pos; }
	uint64_t rdu(size_t pos, int n) { if (!inRange(pos, n)) { fail("baca di luar batas"); return 0; } uint64_t v = 0; for (int k = n - 1; k >= 0; k--) v = (v << 8) | buf_[pos + k]; return v; }
	// array uint: [tipe hitung][hitung][tipe ukuran][nilai...]; mengembalikan posisi akhir
	size_t uarr(size_t pos, std::vector<uint32_t> &out) {
		out.clear();
		if (!inRange(pos, 1)) { fail("array uint"); return pos; }
		// [k2-S20] Ukuran hitung/elemen 0..8 byte (bukan 1..4): penulis PSB memakai ukuran minimum, sehingga array yang semua nilainya 0
		// (mis. satu kunci berid 0) bertipe 0x0C = elemen 0 byte. .scn terjemahan (patch2/LLL) memakainya -> sebelumnya gagal "tipe ukuran".
		int ct = (int)buf_[pos] - 0x0C; pos++;
		if (ct < 0 || ct > 8) { fail("tipe hitung"); return pos; }
		uint64_t cnt = rdu(pos, ct); pos += ct;
		if (!inRange(pos, 1)) { fail("array uint"); return pos; }
		int es = (int)buf_[pos] - 0x0C; pos++;
		if (es < 0 || es > 8) { fail("tipe ukuran"); return pos; }
		if (es == 0) {
			if (cnt > (1u << 24)) { fail("hitung terlalu besar"); return pos; }
			out.assign((size_t)cnt, 0);
			return pos;
		}
		if (cnt > (buf_.size() - pos) / es) { fail("hitung terlalu besar"); return pos; }
		out.resize((size_t)cnt);
		for (size_t k = 0; k < cnt; k++) out[k] = (uint32_t)rdu(pos + k * es, es);
		return pos + (size_t)cnt * es;
	}
	void loadNames() {
		std::vector<uint32_t> base, check, leaves;
		size_t p = uarr(offNames_, base); p = uarr(p, check); p = uarr(p, leaves);
		if (!ok_) return;
		for (size_t k = 0; k < leaves.size(); k++) {
			std::string s; uint32_t n = leaves[k]; int guard = 0;
			std::vector<int> ch;
			while (true) {
				if (n >= check.size()) { fail("trie: indeks"); return; }
				uint32_t par = check[n];
				if (par >= base.size()) { fail("trie: induk"); return; }
				ch.push_back((int)n - (int)base[par]);
				n = par;
				if (n == 0 || ++guard > 512) break;
			}
			if (!ch.empty() && ch[0] == 0) ch.erase(ch.begin());
			for (size_t q = ch.size(); q-- > 0; ) s.push_back((char)ch[q]);
			names_.push_back(s);
		}
	}
	void loadStrings() {
		std::vector<uint32_t> offs; uarr(offStrings_, offs); if (!ok_) return;
		for (size_t k = 0; k < offs.size(); k++) {
			size_t s = (size_t)offStrData_ + offs[k]; size_t e = s;
			while (e < buf_.size() && buf_[e] != 0) e++;
			if (e >= buf_.size()) { fail("string tidak berakhir"); return; }
			strings_.push_back(std::string((const char*)&buf_[s], e - s));
		}
	}
	size_t value(size_t pos, Value &v, int depth) {
		if (depth > 64 || !inRange(pos, 1)) { fail("nilai"); return pos; }
		uint8_t t = buf_[pos++];
		if (t == 0 || t == 1) { v.t = Value::Null; return pos; }
		if (t == 2 || t == 3) { v.t = Value::Bool; v.b = (t == 3); return pos; }
		if (t == 4) { v.t = Value::Int; v.i = 0; return pos; }
		if (t >= 5 && t <= 12) {
			int n = t - 4; uint64_t u = rdu(pos, n); v.t = Value::Int;
			if (n < 8 && (u >> (n * 8 - 1)) & 1) v.i = (int64_t)u - (int64_t)(1ull << (n * 8)); else v.i = (int64_t)u;
			return pos + n;
		}
		if (t >= 0x15 && t <= 0x18) { int n = t - 0x14; uint64_t i = rdu(pos, n); if (i >= strings_.size()) { fail("indeks string"); return pos; } v.t = Value::Str; v.s = strings_[(size_t)i]; return pos + n; }
		if (t >= 0x19 && t <= 0x1C) { int n = t - 0x18; v.t = Value::Res; v.r.index = (uint32_t)rdu(pos, n); v.r.extra = false; return pos + n; }
		if (t >= 0x22 && t <= 0x25) { int n = t - 0x21; v.t = Value::Res; v.r.index = (uint32_t)rdu(pos, n); v.r.extra = true; return pos + n; }
		if (t == 0x1D) { v.t = Value::Real; v.d = 0; return pos; }
		if (t == 0x1E) { uint32_t u = (uint32_t)rdu(pos, 4); float f; memcpy_(&f, &u, 4); v.t = Value::Real; v.d = f; return pos + 4; }
		if (t == 0x1F) { uint64_t u = rdu(pos, 8); double f; memcpy_(&f, &u, 8); v.t = Value::Real; v.d = f; return pos + 8; }
		if (t == 0x20) {
			std::vector<uint32_t> offs; size_t end = uarr(pos, offs); if (!ok_) return pos;
			v.t = Value::Arr; v.a.resize(offs.size());
			for (size_t k = 0; k < offs.size() && ok_; k++) value(end + offs[k], v.a[k], depth + 1);
			return end;
		}
		if (t == 0x21) {
			std::vector<uint32_t> ids, offs; size_t p = uarr(pos, ids); size_t end = uarr(p, offs); if (!ok_) return pos;
			if (ids.size() != offs.size()) { fail("objek: jumlah"); return pos; }
			v.t = Value::Obj; v.o.resize(ids.size());
			for (size_t k = 0; k < ids.size() && ok_; k++) {
				if (ids[k] >= names_.size()) { fail("indeks nama"); return pos; }
				v.o[k].first = names_[ids[k]];
				value(end + offs[k], v.o[k].second, depth + 1);
			}
			return end;
		}
		fail("tipe nilai tidak dikenal"); return pos;
	}
	static void memcpy_(void *d, const void *s, size_t n) { for (size_t k = 0; k < n; k++) ((uint8_t*)d)[k] = ((const uint8_t*)s)[k]; }
public:
	Value root;
	const std::string &error() const { return err_; }
	bool load(const uint8_t *data, size_t size) {
		buf_.assign(data, data + size); ok_ = true; err_.clear(); names_.clear(); strings_.clear(); root = Value();
		if (size < 0x24 || !(buf_[0] == 'P' && buf_[1] == 'S' && buf_[2] == 'B' && buf_[3] == 0)) return fail("bukan PSB");
		uint32_t ver = (uint32_t)rdu(4, 2);
		if (ver < 2 || ver > 4) return fail("versi PSB tidak didukung");
		if (rdu(6, 2) & 0xffff) { /* flag enkripsi: sampel menyetel 1 namun tetap terbaca; lanjutkan */ }
		hdrLen_ = (uint32_t)rdu(8, 4); offNames_ = (uint32_t)rdu(12, 4); offStrings_ = (uint32_t)rdu(16, 4); offStrData_ = (uint32_t)rdu(20, 4);
		offChOff_ = (uint32_t)rdu(24, 4); offChLen_ = (uint32_t)rdu(28, 4); offChData_ = (uint32_t)rdu(32, 4); offEntries_ = (uint32_t)rdu(36, 4);
		if (ver >= 4 && size >= 0x38) { exOff_ = (uint32_t)rdu(0x2c, 4); exLen_ = (uint32_t)rdu(0x30, 4); exData_ = (uint32_t)rdu(0x34, 4); }
		if (!ok_) return false;
		loadNames(); if (!ok_) return false;
		loadStrings(); if (!ok_) return false;
		uarr(offChOff_, choff_); uarr(offChLen_, chlen_);
		if (ver >= 4 && exOff_) { uarr(exOff_, exoffs_); uarr(exLen_, exlens_); }
		if (!ok_) return false;
		value(offEntries_, root, 0);
		return ok_;
	}
	// data mentah sebuah resource (bukan salinan); false bila di luar batas
	bool resource(const ResRef &r, const uint8_t *&p, size_t &len) const {
		const std::vector<uint32_t> &o = r.extra ? exoffs_ : choff_, &l = r.extra ? exlens_ : chlen_;
		size_t base = r.extra ? exData_ : offChData_;
		if (r.index >= o.size() || r.index >= l.size()) return false;
		size_t s = base + (size_t)o[r.index];
		if (s > buf_.size() || (size_t)l[r.index] > buf_.size() - s) return false;
		p = &buf_[s]; len = l[r.index]; return true;
	}
};

// Dekoder tekstur "RL": kontrol bit7 -> ulang piksel berikutnya (b&0x7f)+3 kali; selain itu b+1 piksel literal. 4 byte/piksel (B,G,R,A).
// unit = ukuran satu piksel dalam byte: 4 (RGBA8) atau 1 (indeks palet 8 bit).  [k2-S20]
inline bool rlDecode(const uint8_t *src, size_t n, size_t expectBytes, std::vector<uint8_t> &out, size_t unit = 4) {
	out.clear(); out.reserve(expectBytes);
	size_t i = 0;
	while (i < n) {
		uint8_t b = src[i++];
		if (b & 0x80) {
			size_t ln = (size_t)(b & 0x7f) + 3;
			if (n - i < unit) return false;
			if (out.size() + ln * unit > expectBytes) return false;
			for (size_t k = 0; k < ln; k++) out.insert(out.end(), src + i, src + i + unit);
			i += unit;
		} else {
			size_t ln = (size_t)b + 1;
			if (n - i < ln * unit || out.size() + ln * unit > expectBytes) return false;
			out.insert(out.end(), src + i, src + i + ln * unit); i += ln * unit;
		}
	}
	return out.size() == expectBytes;
}

} // namespace psb

namespace motion {

typedef double Mat[2][3];   // [[a,b,tx],[c,d,ty]]

inline void matMul(const Mat A, const Mat B, Mat R) {
	Mat T;
	T[0][0] = A[0][0]*B[0][0] + A[0][1]*B[1][0]; T[0][1] = A[0][0]*B[0][1] + A[0][1]*B[1][1]; T[0][2] = A[0][0]*B[0][2] + A[0][1]*B[1][2] + A[0][2];
	T[1][0] = A[1][0]*B[0][0] + A[1][1]*B[1][0]; T[1][1] = A[1][0]*B[0][1] + A[1][1]*B[1][1]; T[1][2] = A[1][0]*B[0][2] + A[1][1]*B[1][2] + A[1][2];
	for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++) R[r][c] = T[r][c];
}

// Kurva Bezier kubik: x(t)=u -> y(t) (kurva {x:[4], y:[4]}). Tanpa kurva = linear.
inline double bezier(const psb::Value *curve, double u) {
	if (!curve || curve->t != psb::Value::Obj) return u;
	const psb::Value *xs = curve->get("x"), *ys = curve->get("y");
	if (!xs || !ys || xs->t != psb::Value::Arr || ys->t != psb::Value::Arr || xs->a.size() < 4 || ys->a.size() < 4) return u;
	double x[4], y[4];
	for (int k = 0; k < 4; k++) { x[k] = xs->a[k].num(); y[k] = ys->a[k].num(); }
	auto B = [](const double *p, double t) { double m = 1 - t; return m*m*m*p[0] + 3*m*m*t*p[1] + 3*m*t*t*p[2] + t*t*t*p[3]; };
	double lo = 0, hi = 1;
	for (int k = 0; k < 40; k++) { double mid = (lo + hi) / 2; if (B(x, mid) < u) lo = mid; else hi = mid; }
	return B(y, (lo + hi) / 2);
}

struct State { double coord[3] = {0, 0, 0}, zx = 1, zy = 1, angle = 0, opa = 255, ox = 0, oy = 0; std::string src; bool hasSrc = false; int bm = 0; double srcStart = 0, srcOffset = 0; };
// Pencari sub-motion untuk layer tipe 3 (src "motion/<objek>/<motion>"): kembalikan daftar layer + lastTime.
// `motionObj` (keluaran) = objek motion, dipakai untuk membaca `parameter`.
typedef std::function<const psb::Value *(const std::string &src, double &lastTime, const psb::Value *&motionObj)> SubMotion;
typedef std::map<std::string, double> Vars;   // diisi Motion.Player.setVariable

inline double numOr(const psb::Value *c, const char *k, double def) { const psb::Value *v = c ? c->get(k) : nullptr; return (v && v->isNum()) ? v->num() : def; }
inline void coordOf(const psb::Value *c, double out[3]) {
	out[0] = out[1] = out[2] = 0;
	const psb::Value *v = c ? c->get("coord") : nullptr;
	if (v && v->t == psb::Value::Arr) for (size_t k = 0; k < 3 && k < v->a.size(); k++) out[k] = v->a[k].num();
}
inline double lerp(double a, double b, double e) { return a + (b - a) * e; }

// [k2-S30] Motion berparameter (mis. logo_sel dengan id "language"): frame dipilih oleh nilai variabel, BUKAN oleh waktu.
// posisi = (nilai - rangeBegin) / (rangeEnd - rangeBegin) * division. Variabel yang belum diset bernilai 0.
// Disimpulkan dari data title_bg*.mtn Angelic Chaos (frame 0..3 = logo jp/en/cn/tw); hanya parameter pertama yang dipakai.
inline bool parameterTime(const psb::Value *motionObj, const Vars *vars, double &pos) {
	const psb::Value *pl = motionObj ? motionObj->get("parameter") : nullptr;
	if (!pl || pl->t != psb::Value::Arr || pl->a.empty() || pl->a[0].t != psb::Value::Obj) return false;
	const psb::Value &p = pl->a[0];
	const psb::Value *id = p.get("id");
	if (!id || id->t != psb::Value::Str || numOr(&p, "enabled", 1) == 0) return false;
	double v = 0;
	if (vars) { Vars::const_iterator it = vars->find(id->s); if (it != vars->end()) v = it->second; }
	double b = numOr(&p, "rangeBegin", 0), e = numOr(&p, "rangeEnd", 0), div = numOr(&p, "division", e - b);
	pos = (e != b) ? (v - b) / (e - b) * div : 0;
	if (numOr(&p, "discretization", 0) != 0) pos = std::floor(pos + 0.5);
	double last = numOr(motionObj, "lastTime", 0);
	pos = std::max(0.0, std::min(pos, std::max(last - 0.001, 0.0)));
	return true;
}

// Keadaan layer pada waktu t; false bila layer tidak aktif (belum mulai / frame kosong).
inline bool frameState(const psb::Value &layer, double t, State &st) {
	const psb::Value *fl = layer.get("frameList");
	if (!fl || fl->t != psb::Value::Arr) return false;
	int idx = -1;
	for (size_t k = 0; k < fl->a.size(); k++) { const psb::Value *tm = fl->a[k].get("time"); if (tm && tm->num() <= t) idx = (int)k; }
	if (idx < 0) return false;
	const psb::Value &fr = fl->a[idx];
	const psb::Value *c = fr.get("content");
	if (!c || c->t != psb::Value::Obj) return false;
	st = State();
	coordOf(c, st.coord);
	st.zx = numOr(c, "zx", 1.0); st.zy = numOr(c, "zy", 1.0); st.angle = numOr(c, "angle", 0.0); st.opa = numOr(c, "opa", 255);
	st.ox = numOr(c, "ox", 0); st.oy = numOr(c, "oy", 0); st.bm = (int)numOr(c, "bm", 0);
	const psb::Value *s = c->get("src"); if (s && s->t == psb::Value::Str) { st.src = s->s; st.hasSrc = true; }
	const psb::Value *tm0 = fr.get("time"); st.srcStart = tm0 ? tm0->num() : 0; st.srcOffset = numOr(c->get("motion"), "timeOffset", 0);
	const psb::Value *ft = fr.get("type");
	if (ft && ft->integer() == 3 && (size_t)idx + 1 < fl->a.size()) {
		const psb::Value &nx = fl->a[idx + 1]; const psb::Value *nc = nx.get("content");
		if (nc && nc->t == psb::Value::Obj) {
			double t0 = fr.get("time")->num(), t1 = nx.get("time") ? nx.get("time")->num() : t0;
			if (t1 > t0) {
				double u = (t - t0) / (t1 - t0);
				double ec = bezier(c->get("ccc"), u), ez = bezier(c->get("zcc"), u), ea = bezier(c->get("acc"), u);
				double c0[3], c1[3]; coordOf(c, c0); coordOf(nc, c1);
				for (int k = 0; k < 3; k++) st.coord[k] = lerp(c0[k], c1[k], ec);
				st.zx = lerp(numOr(c, "zx", 1.0), numOr(nc, "zx", 1.0), ez);
				st.zy = lerp(numOr(c, "zy", 1.0), numOr(nc, "zy", 1.0), ez);
				st.angle = lerp(numOr(c, "angle", 0.0), numOr(nc, "angle", 0.0), ea);
				st.opa = lerp(numOr(c, "opa", 255), numOr(nc, "opa", 255), ea);
			}
		}
	}
	return true;
}

inline void localMat(const State &st, Mat M) {
	const double PI = 3.14159265358979323846;
	double a = st.angle * PI / 180.0, ca = std::cos(a), sa = std::sin(a);
	M[0][0] = ca * st.zx; M[0][1] = -sa * st.zy; M[0][2] = st.coord[0];
	M[1][0] = sa * st.zx; M[1][1] =  ca * st.zy; M[1][2] = st.coord[1];
}

struct DrawCmd {
	std::string src;       // "src/<grup>/<ikon>"
	Mat m;                 // piksel ikon (setelah dikurangi titik tumpu) -> kanvas
	double opacity;        // 0..1
	int bm;                // mode blend mentah (belum ditafsirkan)
};

// Kumpulkan perintah gambar (bawah -> atas) untuk satu motion pada waktu t. `origin` = pemetaan koordinat motion ke kanvas
// (mis. translasi ke tengah layar). `iconOrigin(src, &ox, &oy)` memberi titik tumpu ikon; false = ikon tidak ada (dilewati).
template <class IconOrigin>
void collect(const psb::Value &layers, double t, const Mat origin, IconOrigin iconOrigin, std::vector<DrawCmd> &out, int depthLimit = 32, const SubMotion &sub = SubMotion(),
		const Vars *vars = nullptr, const psb::Value *motionObj = nullptr) {
	struct Rec {
		static void run(const psb::Value &layer, const Mat parent, double opaParent, double t, double clock, bool param, IconOrigin &io, std::vector<DrawCmd> &out, int depth, int limit, const SubMotion &sub, const Vars *vars) {
			if (depth > limit) return;
			// [k2-S29] Field "visible" pada layer SENGAJA diabaikan. Bukti dari .mtn LimeLight: kedua layer title_logo di semua judul
			// bertanda visible=0 padahal di versi PC logo tampil; di versi trial seluruh grup ilustrasi judul juga visible=0.
			// Kesimpulan (inferensi, bukan dari motionplayer.dll): tanda itu milik editor; aktif/tidaknya layer ditentukan frameList.
			State st; if (!frameState(layer, t, st)) return;
			Mat L, M; localMat(st, L); matMul(parent, L, M);
			double opa = opaParent * (st.opa / 255.0);
			const psb::Value *ty = layer.get("type");
			if (ty && ty->integer() == 0 && st.hasSrc) {
				double ox, oy;
				if (io(st.src, ox, oy)) {
					DrawCmd d; d.src = st.src;
					// [k2-S20] Titik tumpu gambar pada ikon = (originX + ox, originY + oy). S19 memakai (originX - ox, originY - oy): salah tanda.
					// Bukti (yuzulogo.mtn, daun yuzu_ha: ikon 186x56, origin 93,28, ox/oy 91,21): posisi daun animasi saat diam (t=204) harus sama dengan
					// logo statis penuh (t=215); selisih terukur (-183,-42) px = pergeseran tepat akibat tanda ini. Lemon (ox=oy=0) tidak terpengaruh.
					Mat T = {{1, 0, -(ox + st.ox)}, {0, 1, -(oy + st.oy)}};
					matMul(M, T, d.m); d.opacity = opa; d.bm = st.bm; out.push_back(d);
				}
			}
			if (ty && ty->integer() == 3 && st.hasSrc && sub) {
				double last = 0;
				const psb::Value *mo = nullptr;
				const psb::Value *ls = sub(st.src, last, mo);
				if (ls && ls->t == psb::Value::Arr) {
					// ASUMSI: waktu lokal = sejak frame mulai + timeOffset, dijepit ke [0, lastTime-1]
					// Di motion berparameter, waktu frame hanyalah posisi parameter; anak memakai waktu berjalan induknya.
					const double elapsed = std::max(0.0, (param ? clock : clock - st.srcStart) + st.srcOffset);
					double lt = std::min(elapsed, std::max(last - 1.0, 0.0)), pos = 0;
					const bool childParam = parameterTime(mo, vars, pos);
					Mat T = {{1, 0, -st.ox}, {0, 1, -st.oy}}, S; matMul(M, T, S);
					for (size_t k = 0; k < ls->a.size(); k++) run(ls->a[k], S, opa, childParam ? pos : lt, childParam ? elapsed : lt, childParam, io, out, depth + 1, limit, sub, vars);
				}
			}
			const psb::Value *ch = layer.get("children");
			if (ch && ch->t == psb::Value::Arr) for (size_t k = 0; k < ch->a.size(); k++) run(ch->a[k], M, opa, t, clock, param, io, out, depth + 1, limit, sub, vars);
		}
	};
	if (layers.t != psb::Value::Arr) return;
	double pos = 0;
	const bool param = parameterTime(motionObj, vars, pos);
	for (size_t k = 0; k < layers.a.size(); k++) Rec::run(layers.a[k], origin, 1.0, param ? pos : t, t, param, iconOrigin, out, 0, depthLimit, sub, vars);
}

} // namespace motion
#endif
