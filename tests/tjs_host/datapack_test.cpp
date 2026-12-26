// Uji K2DataPack.h dengan mesin TJS2 repo: simpan lalu muat kembali. Tautkan dengan work/obj (lihat build_and_run.sh).
#include "tjsCommHead.h"
#include "tjs.h"
#include "tjsBinarySerializer.h"
#include "tjsNative.h"
#include "../../src/core/base/K2DataPack.h"
#include <cstdio>
using namespace TJS;
struct BS : tTJSBinaryStream { FILE *f; BS(FILE *f) : f(f) {} ~BS() { fclose(f); }
	tjs_uint64 TJS_INTF_METHOD Seek(tjs_int64 o, tjs_int w) override { fseek(f, (long)o, w); return ftell(f); }
	tjs_uint TJS_INTF_METHOD Read(void *b, tjs_uint n) override { return (tjs_uint)fread(b, 1, n, f); }
	tjs_uint TJS_INTF_METHOD Write(const void *b, tjs_uint n) override { return (tjs_uint)fwrite(b, 1, n, f); }
	tjs_uint64 TJS_INTF_METHOD GetSize() override { long c = ftell(f); fseek(f, 0, 2); long n = ftell(f); fseek(f, c, 0); return n; } };
static tTJSBinaryStream *open_(const tTJSString &n, const char *m) { FILE *f = fopen(ttstr(n).AsNarrowStdString().c_str(), m); return f ? new BS(f) : NULL; }
static tTJSBinaryStream *rd(const tTJSString &n, const tTJSString &) { return open_(n, "rb"); }
static tTJSBinaryStream *wr(const tTJSString &n, const tTJSString &) { return open_(n, "wb"); }
static tTJS *g;
static tjs_error TJS_INTF_METHOD cb(tTJSVariant *r, tjs_int n, tTJSVariant **p, iTJSDispatch2 *) { return k2datapack::save(r, n, p, g->GetGlobalNoAddRef()); }
int main() {
	TJSCreateBinaryStreamForRead = rd; TJSCreateBinaryStreamForWrite = wr; tTJS *e = new tTJS(); g = e; iTJSDispatch2 *f = TJSCreateNativeClassMethod(cb);
	tTJSVariant v(f, NULL); e->GetGlobalNoAddRef()->PropSet(TJS_MEMBERENSURE, TJS_W("saveDataPack"), NULL, &v, e->GetGlobalNoAddRef());
	tTJSVariant r;
	try { e->ExecScript(TJS_W(
		"var d=%[a:1,s:'halo 日本',l:[1,2,%[x:3]]]; var o=saveDataPack('dp_dict.bin',d,%[compress:1]);"
		"var b=Dictionary.loadStruct('dp_dict.bin'); var arr=[5,'t']; saveDataPack('dp_arr.bin',arr); var c=[]; c.loadStruct('dp_arr.bin');"
		"var fail=0; try{ saveDataPack('dp_x.bin',d,void,1); }catch(e){ fail=1; }"
		"return [typeof o, o.length, b.a, b.s, b.l[2].x, c[0], c[1], fail].join(',');"), &r);
	} catch (eTJSError &x) { printf("GALAT %s\n", x.GetMessage().AsNarrowStdString().c_str()); return 1; }
	printf("%s\n", ttstr(r).AsNarrowStdString().c_str()); return 0;
}
