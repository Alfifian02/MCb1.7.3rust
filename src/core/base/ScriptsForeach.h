// ScriptsForeach.h -- implementasi Scripts.foreach yang setia pada plugin scriptsEx (wtnbgo).
// Dipisahkan ke header agar bisa diuji di host (tests/tjs_host/foreach_test.sh) dengan kode yang sama persis.
//
// Perilaku (sama dengan scriptsEx asli):
//  - Array     : func(indeks, nilai, extra...) untuk tiap ELEMEN (PropGetByNum), bukan untuk tiap member objek Array.
//  - Dictionary: func(nama, nilai, extra...) untuk tiap member yang tidak HIDDEN.
//  - `this` callback: bila closure SUDAH terikat (incontextof), pakai ikatannya; bila BELUM, pakai `this` pemanggil
//    (objthis yang diterima method static). Tanpa ini, fungsi anonim di dalam method kelas kehilangan konteksnya
//    dan anggota kelas (mis. entryUpdate) "does not exist".
//  - Berhenti bila callback mengembalikan nilai selain void; nilai itu menjadi hasil foreach (void = selesai penuh).
#ifndef TVP_SCRIPTS_FOREACH_H
#define TVP_SCRIPTS_FOREACH_H
#include "tjsCommHead.h"
#include "tjsObject.h"
#include <vector>

namespace TVPScriptsForeachImpl {

class tDictIterate : public tTJSDispatch
{
	tTJSVariantClosure Func;
	iTJSDispatch2 *CallerThis;
	tjs_int ExtraNum;
	tTJSVariant **Extra;
public:
	tTJSVariant BreakResult;
	tDictIterate(const tTJSVariantClosure &f, iTJSDispatch2 *callerthis, tjs_int n, tTJSVariant **e)
		: Func(f), CallerThis(callerthis), ExtraNum(n), Extra(e) {}
	tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32 flag, const tjs_char *membername, tjs_uint32 *hint,
		tTJSVariant *result, tjs_int numparams, tTJSVariant **param, iTJSDispatch2 *objthis)
	{
		BreakResult.Clear();
		// param[0]=nama  param[1]=flag  param[2]=nilai
		if(numparams >= 3 && (tjs_int)*param[1] != TJS_HIDDENMEMBER)
		{
			std::vector<tTJSVariant> store(2 + ExtraNum);
			std::vector<tTJSVariant*> args(2 + ExtraNum);
			store[0] = *param[0];
			store[1] = *param[2];
			for(tjs_int i = 0; i < ExtraNum; i++) store[2 + i] = *Extra[i];
			for(tjs_int i = 0; i < 2 + ExtraNum; i++) args[i] = &store[i];
			Func.FuncCall(0, NULL, NULL, &BreakResult, 2 + ExtraNum, &args[0], CallerThis);
		}
		if(result) *result = (tjs_int)(BreakResult.Type() == tvtVoid); // true = lanjut
		return TJS_S_OK;
	}
};

// param[0]=Array/Dictionary  param[1]=callback  param[2..]=argumen tambahan.  objthis = `this` pemanggil.
inline tjs_error Foreach(tTJSVariant *result, tjs_int numparams, tTJSVariant **param, iTJSDispatch2 *objthis)
{
	if(numparams < 2) return TJS_E_BADPARAMCOUNT;
	if(param[0]->Type() != tvtObject || param[1]->Type() != tvtObject) return TJS_E_INVALIDPARAM;
	iTJSDispatch2 *dsp = param[0]->AsObjectNoAddRef();
	if(!dsp) return TJS_E_INVALIDPARAM;
	tTJSVariantClosure func = param[1]->AsObjectClosureNoAddRef();
	if(!func.Object) return TJS_E_INVALIDPARAM;

	const tjs_int extraNum = numparams - 2;
	tTJSVariant **extra = param + 2;

	if(dsp->IsInstanceOf(0, NULL, NULL, TJS_W("Array"), dsp) == TJS_S_TRUE)
	{
		tTJSVariant cnt;
		(void)dsp->PropGet(0, TJS_W("count"), NULL, &cnt, dsp);
		tjs_int count = (tjs_int)cnt;
		std::vector<tTJSVariant> store(2 + extraNum);
		std::vector<tTJSVariant*> args(2 + extraNum);
		for(tjs_int i = 0; i < extraNum; i++) store[2 + i] = *extra[i];
		for(tjs_int i = 0; i < 2 + extraNum; i++) args[i] = &store[i];
		tTJSVariant breakResult;
		for(tjs_int i = 0; i < count; i++)
		{
			store[0] = i;
			store[1].Clear();
			(void)dsp->PropGetByNum(TJS_IGNOREPROP, i, &store[1], dsp);
			breakResult.Clear();
			func.FuncCall(0, NULL, NULL, &breakResult, 2 + extraNum, &args[0], objthis);
			if(breakResult.Type() != tvtVoid) break;
		}
		if(result) *result = breakResult;
		return TJS_S_OK;
	}

	tDictIterate it(func, objthis, extraNum, extra);
	tTJSVariantClosure clo(&it, NULL);
	dsp->EnumMembers(TJS_IGNOREPROP, &clo, dsp);
	if(result) *result = it.BreakResult;
	return TJS_S_OK;
}

} // namespace
#endif
