#pragma once
// [k2-S60] Scripts.saveDataPack(berkas, data [, opsi]): pasangan loadDataPack (patch.tjs).
// Menulis data sebagai struct biner (KBAD100, terbaca Dictionary/Array.loadStruct) dan mengembalikan isi berkas
// sebagai octet (voicemode.tjs menuliskannya lagi dengan Storages.saveOctet). Opsi (compress) diabaikan.
#include <vector>
namespace k2datapack {
using namespace TJS;
inline tjs_error save(tTJSVariant *result, tjs_int numparams, tTJSVariant **param, iTJSDispatch2 *global) {
	if (numparams < 2) return TJS_E_BADPARAMCOUNT;
	// argumen ke-4 (thumbnail) belum didukung: gagal terang-terangan, jangan menyimpan setengah
	if (numparams >= 4 && param[3]->Type() != tvtVoid) return TJS_E_NOTIMPL;
	if (param[1]->Type() != tvtObject || !param[1]->AsObjectNoAddRef()) return TJS_E_INVALIDPARAM;
	iTJSDispatch2 *data = param[1]->AsObjectNoAddRef();
	ttstr name(*param[0]);
	tTJSVariant mode(TJS_W("b"));
	tTJSVariant *args[2] = { param[0], &mode };
	tjs_error hr;
	if (data->IsInstanceOf(0, NULL, NULL, TJS_W("Array"), data) == TJS_S_TRUE) {
		hr = data->FuncCall(0, TJS_W("saveStruct"), NULL, NULL, 2, args, data);
	} else {   // Dictionary.saveStruct adalah method kelas, bukan anggota instance
		tTJSVariant cls, fn;
		hr = global->PropGet(0, TJS_W("Dictionary"), NULL, &cls, global);
		if (TJS_FAILED(hr)) return hr;
		hr = cls.AsObjectNoAddRef()->PropGet(0, TJS_W("saveStruct"), NULL, &fn, cls.AsObjectNoAddRef());
		if (TJS_FAILED(hr)) return hr;
		hr = fn.AsObjectNoAddRef()->FuncCall(0, NULL, NULL, NULL, 2, args, data);
	}
	if (TJS_FAILED(hr)) return hr;
	if (result) {
		tTJSBinaryStream *stream = TJSCreateBinaryStreamForRead(name, TJS_W(""));
		if (!stream) return TJS_E_FAIL;
		std::vector<tjs_uint8> buf;
		try {
			buf.resize((size_t)stream->GetSize());
			if (!buf.empty()) stream->ReadBuffer(buf.data(), (tjs_uint)buf.size());
		} catch (...) { delete stream; throw; }
		delete stream;
		*result = tTJSVariant(buf.data(), (tjs_uint)buf.size());
	}
	return TJS_S_OK;
}
}
