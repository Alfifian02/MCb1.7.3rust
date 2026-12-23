// Uji tata letak teks (textrender/TextLayout.h) dengan lebar tiruan: tiap karakter = 10 px.
#include "textrender/TextLayout.h"
#include <cstdio>
using namespace k2text;
typedef std::u16string S;
static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("GAGAL baris %d: %s\n", __LINE__, #c); } } while (0)
static int w10(const S &s, const Style<char16_t> &) { return 10 * (int)s.size(); }
static std::vector<S> lines(const Layout<char16_t> &l) { std::vector<S> r; int y = -1; for (auto &c : l.chars) { if (c.y != y) { r.push_back(S()); y = c.y; } r.back() += c.text; } return r; }
int main() {
	Style<char16_t> d; d.size = 20; Options o; o.width = 100; o.height = 200; o.lineSpacing = 5;
	{ Layout<char16_t> l; CHECK(l.append(u"%n;Halo dunia luas", d, o, w10)); auto r = lines(l); CHECK(r.size() == 2 && r[0] == u"Halo dunia" && r[1] == u"luas"); CHECK(l.chars[10].x == 0 && l.chars[10].y == 25); }
	{ Layout<char16_t> l; l.append(u"あいうえおかきくけこさ", d, o, w10); auto r = lines(l); CHECK(r.size() == 2 && r[0].size() == 10); }
	{ Layout<char16_t> l; l.append(u"あいうえおかきくけこ。さ", d, o, w10); auto r = lines(l); CHECK(r[0].size() == 11 && r[0].back() == u'。'); }   // kinsoku: 。 tidak di awal baris
	{ Layout<char16_t> l; l.append(u"ab\\ncd", d, o, w10); auto r = lines(l); CHECK(r.size() == 2 && r[1] == u"cd"); }
	{ Layout<char16_t> l; l.append(u"abcdefghijklmnopqrstuvwxy", d, o, w10); auto r = lines(l); CHECK(r.size() == 3 && r[0].size() == 10); }   // kata terlalu panjang dipotong
	{ Layout<char16_t> l; l.append(u"[かん]漢字#ff0000;R#;W%200;B%r;s", d, o, w10); CHECK(l.chars.size() == 6); CHECK(l.chars[0].ruby == u"かん" && l.chars[1].ruby.empty()); CHECK(l.chars[2].st.color == 0xff0000 && l.chars[3].st.color == 0xFFFFFF); CHECK(l.chars[4].st.size == 40 && l.chars[5].st.size == 20); }
	{ Layout<char16_t> l; l.append(u"100% sure & ok", d, o, w10); auto r = lines(l); S all; for (auto &x : r) all += x; CHECK(all.find(u"100%") != S::npos && all.find(u"&") != S::npos); }   // bukan kode
	{ Layout<char16_t> l; Options c = o; c.align = 0; l.append(u"ab", d, c, w10); CHECK(l.chars[0].x == 40); }
	{ Layout<char16_t> l; l.append(u"ab", d, o, w10); l.append(u"cd", d, o, w10); CHECK(l.chars.size() == 4 && l.chars[2].x == 20); l.clear(); CHECK(l.chars.empty()); }
	{ Layout<char16_t> l; Options h = o; h.height = 30; CHECK(!l.append(u"a\\nb", d, h, w10)); }
	// input rusak tidak boleh crash
	{ const char16_t al[] = u"ab %#[]&$;\\n0b1あ。「"; unsigned seed = 7; for (int it = 0; it < 20000; it++) { S s; int n = (seed = seed * 1103515245 + 12345) % 40; for (int k = 0; k < n; k++) s += al[(seed = seed * 1103515245 + 12345) % (sizeof(al) / 2 - 1)]; Layout<char16_t> l; l.append(s, d, o, w10); } checks++; }
	printf("pemeriksaan=%d gagal=%d\n%s\n", checks, fails, fails ? "GAGAL" : "LULUS");
	return fails ? 1 : 0;
}
