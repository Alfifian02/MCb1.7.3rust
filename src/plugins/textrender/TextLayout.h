// TextLayout.h -- tata letak teks untuk TextRenderBase (pengganti textrender.dll)  [k2-S20]
// C++ murni (tanpa TJS) agar bisa diuji di host: tests/tjs_host/textlayout_test.sh
// Kode yang dikenali: \n (baris baru), \x (x apa adanya), %<angka>; (ukuran %), %b0;/%b1; %i0;/%i1; %s0;/%s1; %e0;/%e1; %f<nama>; %r;
//   (%n; dan kode %...; lain diabaikan), #RRGGBB; / #; (warna), [ruby] (ruby untuk karakter berikutnya), &nama; / $nama; dilewati.
// Pembungkusan: per karakter untuk CJK, per KATA untuk huruf Latin (teks terjemahan), dengan kinsoku sederhana.
#ifndef K2_TEXTLAYOUT_H
#define K2_TEXTLAYOUT_H
#include <string>
#include <vector>
#include <functional>

namespace k2text {

template <class C> struct Style {
	int size = 24; bool bold = false, italic = false, shadow = false, edge = false;
	unsigned color = 0xFFFFFF, shadowColor = 0x000000, edgeColor = 0x000000;
	std::basic_string<C> face;
};
template <class C> struct Ch { int x = 0, y = 0, w = 0; std::basic_string<C> text, ruby; Style<C> st; };
struct Options { int width = 0, height = 0, lineSpacing = 4, pitch = 0, rubySize = 10, rubyOffset = 0, align = -1; };   // align: -1 kiri, 0 tengah, 1 kanan

template <class C> struct Layout {
	typedef std::basic_string<C> S;
	std::vector<Ch<C>> chars;
	int cx = 0, cy = 0, lineH = 0; size_t lineStart = 0;

	void clear() { chars.clear(); cx = cy = lineH = 0; lineStart = 0; }

	static bool isLatin(unsigned c) { return c > 0x20 && c < 0x2E80 && !(c >= 0x2000 && c <= 0x206F); }
	static bool in(unsigned c, const char16_t *set) { for (; *set; set++) if ((unsigned)*set == c) return true; return false; }
	static bool noStart(unsigned c) { return in(c, u"、。，．！？」』）】〕〉》・ー…‥,.!?:;)]}ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮ"); }
	static bool noEnd(unsigned c) { return in(c, u"「『（【〔〈《([{"); }

	// geser baris berjalan sesuai align
	void endLine(const Options &o) {
		if (o.align >= 0 && o.width > 0 && lineStart < chars.size()) {
			int right = chars.back().x + chars.back().w, free = o.width - right;
			if (free > 0) { int d = o.align == 0 ? free / 2 : free; for (size_t i = lineStart; i < chars.size(); i++) chars[i].x += d; }
		}
		lineStart = chars.size();
	}
	void newline(const Options &o, int size) {
		endLine(o);
		cy += (lineH > 0 ? lineH : size) + o.lineSpacing; cx = 0; lineH = 0;
	}

	// measure(teks, style) -> lebar piksel. Mengembalikan false bila hasil melewati tinggi area.
	bool append(const S &src, const Style<C> &def, const Options &opt, const std::function<int(const S &, const Style<C> &)> &measure) {
		Options o = opt;   // %L; %C; %R mengubah perataan untuk teks ini saja
		struct Tok { S ch, ruby; Style<C> st; int w; bool nl, cond; };
		std::vector<Tok> toks;
		Style<C> st = def; S pendingRuby;
		auto push = [&](const S &c) { Tok t; t.ch = c; t.ruby = pendingRuby; pendingRuby.clear(); t.st = st; t.w = measure(c, st); t.nl = t.cond = false; toks.push_back(t); };
		auto readTo = [&](size_t &i, C end, S &out) -> bool { size_t j = src.find(end, i); if (j == S::npos) return false; out = src.substr(i, j - i); i = j + 1; return true; };
		for (size_t i = 0; i < src.size();) {
			unsigned c = (unsigned)src[i];
			if (c == '\\' && i + 1 < src.size()) {
				if ((unsigned)src[i + 1] == 'n') { Tok t; t.st = st; t.w = 0; t.nl = true; t.cond = false; toks.push_back(t); }
				else push(S(1, src[i + 1]));
				i += 2; continue;
			}
			if (c == '\n') { Tok t; t.st = st; t.w = 0; t.nl = true; t.cond = false; toks.push_back(t); i++; continue; }
			if (c == '%') {
				S code; size_t j = readCode(src, i, code);
				if (j) {
					unsigned h = code.empty() ? 0 : (unsigned)code[0];
					if (isReline(code)) { Tok t; t.st = st; t.w = 0; t.nl = t.cond = true; toks.push_back(t); }
					else if (code.size() == 1 && (h == 'L' || h == 'C' || h == 'R')) o.align = h == 'L' ? -1 : h == 'C' ? 0 : 1;
					else applyCode(code, def, st);
					i = j; continue;
				}
			}
			if (c == '#') {
				size_t j = i + 1; S code;
				if (readTo(j, (C)';', code) && code.size() <= 8 && isHex(code)) { st.color = code.empty() ? def.color : hexVal(code); i = j; continue; }
			}
			if (c == '[') { size_t j = i + 1; S r; if (readTo(j, (C)']', r)) { pendingRuby = r; i = j; continue; } }
			if (c == '&' || c == '$') {
				size_t j = i + 1; S name;
				if (readTo(j, (C)';', name) && !name.empty() && name.size() <= 64 && name.find((C)' ') == S::npos) { i = j; continue; }
			}
			size_t n = (c >= 0xD800 && c < 0xDC00 && i + 1 < src.size()) ? 2 : 1;
			push(src.substr(i, n)); i += n;
		}
		bool fit = true;
		for (size_t k = 0; k < toks.size(); k++) {
			Tok &t = toks[k];
			if (t.nl) { if (!t.cond || cx > 0) newline(o, t.st.size); continue; }
			unsigned c = (unsigned)t.ch[0];
			int need = t.w;
			if (isLatin(c) && (k == 0 || toks[k - 1].nl || !isLatin((unsigned)toks[k - 1].ch[0])))   // awal kata: ukur seluruh kata
				for (size_t m = k + 1; m < toks.size() && !toks[m].nl && isLatin((unsigned)toks[m].ch[0]); m++) need += o.pitch + toks[m].w;
			if (noEnd(c) && k + 1 < toks.size() && !toks[k + 1].nl) need = t.w + o.pitch + toks[k + 1].w;
			if (o.width > 0 && cx > 0 && !noStart(c)) {
				bool wordFits = cx + need <= o.width;
				bool wordTooLong = need > o.width;   // kata lebih panjang dari baris: potong per huruf
				if ((!wordFits && !wordTooLong) || cx + t.w > o.width) newline(o, t.st.size);
			}
			if (c == ' ' && cx == 0 && !chars.empty()) continue;   // buang spasi di awal baris bungkusan
			Ch<C> ch; ch.x = cx; ch.y = cy; ch.w = t.w; ch.text = t.ch; ch.ruby = t.ruby; ch.st = t.st;
			chars.push_back(ch);
			cx += t.w + o.pitch;
			if (t.st.size > lineH) lineH = t.st.size;
			if (o.height > 0 && cy + t.st.size > o.height) fit = false;
		}
		endLine(o);
		return fit;
	}

	// [k2-S27] Panjang kode "%..." mulai di src[i]; 0 = bukan kode (tampilkan apa adanya).
	// Sintaks dari tagtextconverter.tjs: %b0 %b1 %bd (juga i,s,e), %r %L %C %R %B %S TANPA ';' ; %<angka>; %f<nama>; %; dengan ';'.
	static size_t readCode(const S &src, size_t i, S &code) {
		size_t n = src.size();
		if (i + 1 >= n) return 0;
		unsigned h = (unsigned)src[i + 1], v = i + 2 < n ? (unsigned)src[i + 2] : 0;
		auto semi = [&](size_t j) { return j < n && (unsigned)src[j] == ';' ? j + 1 : j; };
		if (h == ';') { code.clear(); return i + 2; }
		if ((h == 'b' || h == 'i' || h == 's' || h == 'e') && (v == '0' || v == '1' || v == 'd')) { code = src.substr(i + 1, 2); return semi(i + 3); }
		if (h == 'r' || h == 'L' || h == 'C' || h == 'R' || h == 'B' || h == 'S') { code = src.substr(i + 1, 1); return semi(i + 2); }
		size_t end = src.find((C)';', i + 1);
		bool closed = end != S::npos && end - i - 1 <= 64 && src.substr(i + 1, end - i - 1).find((C)' ') == S::npos;
		if (closed) { code = src.substr(i + 1, end - i - 1); return end + 1; }
		if (h == 'p' || h == 'd' || h == 'a') { code = src.substr(i + 1, 1); return i + 2; }
		return 0;
	}
	// [k2-S27] %n; / %n<angka>; (dari tag `xr`): pindah baris HANYA bila baris berjalan sudah berisi.
	static bool isReline(const S &code) {
		if (code.empty() || (unsigned)code[0] != 'n') return false;
		for (size_t i = 1; i < code.size(); i++) if ((unsigned)code[i] < '0' || (unsigned)code[i] > '9') return false;
		return true;
	}
	static bool isHex(const S &s) { for (C ch : s) { unsigned c = (unsigned)ch; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false; } return true; }
	static unsigned hexVal(const S &s) { unsigned v = 0; for (C ch : s) { unsigned c = (unsigned)ch; v = v * 16 + (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); } return v; }
	static void applyCode(const S &code, const Style<C> &def, Style<C> &st) {
		if (code.empty()) { st = def; return; }
		unsigned h = (unsigned)code[0];
		if (code.size() == 1 && h == 'B') { st.size = def.size * 5 / 4; return; }   // besar/kecil: rasio PERKIRAAN
		if (code.size() == 1 && h == 'S') { st.size = def.size * 3 / 4; return; }
		if (code.size() == 2 && (unsigned)code[1] == 'd') {
			if (h == 'b') st.bold = def.bold; else if (h == 'i') st.italic = def.italic; else if (h == 's') st.shadow = def.shadow; else if (h == 'e') st.edge = def.edge;
			return;
		}
		if (h >= '0' && h <= '9') { long v = 0; for (C ch : code) { unsigned c = (unsigned)ch; if (c < '0' || c > '9') return; v = v * 10 + (c - '0'); if (v > 1000) return; } if (v > 0) st.size = (int)(def.size * v / 100); return; }
		bool on = code.size() > 1 && (unsigned)code[1] == '1', flag = code.size() == 2 && ((unsigned)code[1] == '0' || (unsigned)code[1] == '1');
		if (h == 'b' && flag) st.bold = on;
		else if (h == 'i' && flag) st.italic = on;
		else if (h == 's' && flag) st.shadow = on;
		else if (h == 'e' && flag) st.edge = on;
		else if (h == 'r' && code.size() == 1) st = def;
		else if (h == 'f' && code.size() > 1) st.face = code.substr(1);
	}
};

// [k2-S27] Perilaku clear() yang dibutuhkan mode novel. Skrip game memanggil clear() sebelum SETIAP kalimat (custom.tjs),
// tetapi redrawMessageText() merender semua kalimat lalu mengambil hurufnya sekali -> clear() saja tidak boleh menghapus halaman.
//  - setRenderSize() lalu clear() = hapus total (jalur ganti halaman: MsgwinRender._clear -> init -> setRenderSize).
//  - clear() saja = tertunda: render berikutnya yang diawali "%n" MENYAMBUNG halaman, selain itu mulai dari kosong.
//  - clear() tertunda setelah render yang meluap membatalkan render itu (percobaan ulang dengan huruf lebih kecil).
//  - base = awal huruf yang dirender sejak getCharacters() terakhir (hanya itu yang dikembalikan, agar tak digambar dua kali).
// ASUMSI: disusun dari urutan panggilan bytecode; perilaku textrender.dll asli tidak bisa diamati langsung.
template <class C> struct Page {
	typedef std::basic_string<C> S;
	Layout<C> layout, snap;
	bool soft = false, sized = false, over = false, fresh = true;
	size_t base = 0;
	void reset() { layout.clear(); soft = over = false; fresh = true; base = 0; }
	void setSize() { sized = true; }
	void clear() { if (sized) reset(); else soft = true; sized = false; }
	void beginRender(const S &text) {
		sized = false;
		if (soft) {
			if (over) layout = snap;
			if (!(text.size() >= 2 && (unsigned)text[0] == '%' && (unsigned)text[1] == 'n')) reset();
			soft = over = false;
			snap = layout;
		}
		if (fresh) { base = layout.chars.size(); fresh = false; }
	}
	size_t count() const { return layout.chars.size() - base; }   // huruf milik render terakhir
};

} // namespace k2text
#endif
