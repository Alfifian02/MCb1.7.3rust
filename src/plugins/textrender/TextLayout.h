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
	bool append(const S &src, const Style<C> &def, const Options &o, const std::function<int(const S &, const Style<C> &)> &measure) {
		struct Tok { S ch, ruby; Style<C> st; int w; bool nl; };
		std::vector<Tok> toks;
		Style<C> st = def; S pendingRuby;
		auto push = [&](const S &c) { Tok t; t.ch = c; t.ruby = pendingRuby; pendingRuby.clear(); t.st = st; t.w = measure(c, st); t.nl = false; toks.push_back(t); };
		auto readTo = [&](size_t &i, C end, S &out) -> bool { size_t j = src.find(end, i); if (j == S::npos) return false; out = src.substr(i, j - i); i = j + 1; return true; };
		for (size_t i = 0; i < src.size();) {
			unsigned c = (unsigned)src[i];
			if (c == '\\' && i + 1 < src.size()) {
				if ((unsigned)src[i + 1] == 'n') { Tok t; t.st = st; t.w = 0; t.nl = true; toks.push_back(t); }
				else push(S(1, src[i + 1]));
				i += 2; continue;
			}
			if (c == '\n') { Tok t; t.st = st; t.w = 0; t.nl = true; toks.push_back(t); i++; continue; }
			if (c == '%') {
				size_t j = i + 1; S code;
				if (readTo(j, (C)';', code) && code.size() <= 64) { applyCode(code, def, st); i = j; continue; }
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
			if (t.nl) { newline(o, t.st.size); continue; }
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

	static bool isHex(const S &s) { for (C ch : s) { unsigned c = (unsigned)ch; if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false; } return true; }
	static unsigned hexVal(const S &s) { unsigned v = 0; for (C ch : s) { unsigned c = (unsigned)ch; v = v * 16 + (c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10); } return v; }
	static void applyCode(const S &code, const Style<C> &def, Style<C> &st) {
		if (code.empty()) { st = def; return; }
		unsigned h = (unsigned)code[0];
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

} // namespace k2text
#endif
