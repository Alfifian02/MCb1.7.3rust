// ScriptsHasProperty.h -- fungsi global hasProperty(name)  [k2-S20]
// Dipanggil tanpa kualifikasi dari skrip game (action.tjs): true bila `this` PEMANGGIL punya anggota `name`.
// Sebelumnya disediakan tambalan TJS di patch game (k2-S18b); dipindahkan ke engine agar tidak perlu patch per VN.
// Dipisahkan ke header agar bisa diuji di host (tests/tjs_host/engine_shims_test.sh).
#ifndef ScriptsHasPropertyH
#define ScriptsHasPropertyH
#include "tjsCommHead.h"
#include "tjsInterface.h"
#include "tjsObject.h"

namespace TVPScriptsHasProperty {

class tFunc : public tTJSDispatch
{
public:
	tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32 flag, const tjs_char *membername, tjs_uint32 *hint,
		tTJSVariant *result, tjs_int numparams, tTJSVariant **param, iTJSDispatch2 *objthis)
	{
		if(membername) return tTJSDispatch::FuncCall(flag, membername, hint, result, numparams, param, objthis);
		if(numparams < 1) return TJS_E_BADPARAMCOUNT;
		bool has = false;
		if(objthis)
		{
			ttstr name(*param[0]);
			tTJSVariant v;
			try { has = TJS_SUCCEEDED(objthis->PropGet(TJS_MEMBERMUSTEXIST, name.c_str(), NULL, &v, objthis)); }
			catch(...) { has = false; }
		}
		if(result) *result = (tjs_int)(has ? 1 : 0);
		return TJS_S_OK;
	}
};

// daftarkan global.hasProperty bila belum ada
inline void Register(iTJSDispatch2 *global)
{
	iTJSDispatch2 *fn = new tFunc();
	tTJSVariant val(fn);
	fn->Release();
	global->PropSet(TJS_MEMBERENSURE | TJS_IGNOREPROP, TJS_W("hasProperty"), NULL, &val, global);
}

} // namespace TVPScriptsHasProperty
#endif
