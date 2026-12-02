// windowEx_shim.cpp -- windowEx.dll lintas platform (S19). BUKAN port wamsoft/windowEx (itu memakai HWND/menu/IME Win32).
//
// Latar: skrip game memanggil Plugins.link("windowEx.dll") lalu memakai Window.getNotificationNum / setMessageHook /
// registerExEvent / getWindowRect / ... Di fork anggota-anggota itu tidak ada, sehingga mis. keybinder.tjs jatuh pada
// `Window.getNotificationNum` (log 2026-12-02 01:34:22). Biner APK 1.3.9 memuat string UTF-16 semua nama ini (diperiksa:
// getNotificationNum, setMessageHook, registerExEvent, getClientRect, getWindowRect, getNormalRect, getCursorPos,
// getDisplayMonitors, getMonitorInfo, ncHitTest, showRestore, disableResize, setWindowIcon, resetWindowIcon,
// exSystemMenu, focusMenuByKey, maximized, nchtXxx, MenuItem.rightJustify), jadi implementasinya memang ada di sana
// sebagai pengganti, tetapi sumbernya tidak ada di source build.
//
// Kebijakan: tiruan yang AMAN, bukan emulasi.
//  - getNotificationNum/Name: tabel nomor pesan Windows (konstanta saja, tanpa API Win32). Nama tak dikenal -> -1.
//  - registerExEvent / setMessageHook / setWindowIcon / resetWindowIcon / focusMenuByKey: no-op (callback onXxx tidak pernah datang).
//  - getClientRect/getWindowRect/getNormalRect: %[x,y,w,h] dari properti Window (innerWidth/innerHeight/left/top/width/height);
//    void bila properti tak terbaca (sesuai manual windowEx: void = gagal).
//  - getCursorPos: void (tidak ada kursor global di Android). getDisplayMonitors/getMonitorInfo: satu monitor = area jendela.
//  - ncHitTest: HTCLIENT (1). showRestore: no-op. Properti maximized=false, disableResize/exSystemMenu disimpan apa adanya.
// ASUMSI: nilai-nilai ini cukup untuk jalur Android; belum diuji di perangkat.
#include "ncbind/ncbind.hpp"
#include "tjsDictionary.h"
#include "tjsArray.h"
#include <map>
#include <string>

#define NCB_MODULE_NAME TJS_W("windowEx.dll")

namespace {

struct WmEntry { const char *name; int num; };
// Nomor pesan Windows (stabil, dari winuser.h) tanpa awalan WM_.
const WmEntry kWm[] = {
	{"NULL",0x0},{"CREATE",0x1},{"DESTROY",0x2},{"MOVE",0x3},{"SIZE",0x5},{"ACTIVATE",0x6},{"SETFOCUS",0x7},{"KILLFOCUS",0x8},
	{"ENABLE",0xA},{"SETREDRAW",0xB},{"PAINT",0xF},{"CLOSE",0x10},{"QUERYENDSESSION",0x11},{"QUIT",0x12},{"ERASEBKGND",0x14},
	{"SHOWWINDOW",0x18},{"ACTIVATEAPP",0x1C},{"SETCURSOR",0x20},{"MOUSEACTIVATE",0x21},{"GETMINMAXINFO",0x24},{"WINDOWPOSCHANGING",0x46},
	{"WINDOWPOSCHANGED",0x47},{"DISPLAYCHANGE",0x7E},{"NCCREATE",0x81},{"NCDESTROY",0x82},{"NCCALCSIZE",0x83},{"NCHITTEST",0x84},
	{"NCPAINT",0x85},{"NCACTIVATE",0x86},{"NCMOUSEMOVE",0xA0},{"NCLBUTTONDOWN",0xA1},{"NCLBUTTONUP",0xA2},{"NCLBUTTONDBLCLK",0xA3},
	{"NCRBUTTONDOWN",0xA4},{"NCRBUTTONUP",0xA5},{"NCRBUTTONDBLCLK",0xA6},{"NCMBUTTONDOWN",0xA7},{"NCMBUTTONUP",0xA8},
	{"KEYDOWN",0x100},{"KEYUP",0x101},{"CHAR",0x102},{"DEADCHAR",0x103},{"SYSKEYDOWN",0x104},{"SYSKEYUP",0x105},{"SYSCHAR",0x106},
	{"IME_STARTCOMPOSITION",0x10D},{"IME_ENDCOMPOSITION",0x10E},{"IME_COMPOSITION",0x10F},{"INITDIALOG",0x110},{"COMMAND",0x111},
	{"SYSCOMMAND",0x112},{"TIMER",0x113},{"HSCROLL",0x114},{"VSCROLL",0x115},{"INITMENU",0x116},{"INITMENUPOPUP",0x117},
	{"MENUSELECT",0x11F},{"MENUCHAR",0x120},{"ENTERIDLE",0x121},{"MOUSEMOVE",0x200},{"LBUTTONDOWN",0x201},{"LBUTTONUP",0x202},
	{"LBUTTONDBLCLK",0x203},{"RBUTTONDOWN",0x204},{"RBUTTONUP",0x205},{"RBUTTONDBLCLK",0x206},{"MBUTTONDOWN",0x207},{"MBUTTONUP",0x208},
	{"MBUTTONDBLCLK",0x209},{"MOUSEWHEEL",0x20A},{"SIZING",0x214},{"CAPTURECHANGED",0x215},{"MOVING",0x216},{"ENTERSIZEMOVE",0x231},
	{"EXITSIZEMOVE",0x232},{"DROPFILES",0x233},{"MOUSEHOVER",0x2A1},{"MOUSELEAVE",0x2A3},{"DPICHANGED",0x2E0},{"DWMCOMPOSITIONCHANGED",0x31E},
};
const size_t kWmCount = sizeof(kWm) / sizeof(kWm[0]);

ttstr asciiToTtstr(const char *s) { ttstr r; for (; *s; ++s) r += ttstr(tjs_char(*s)); return r; }

bool getInt(iTJSDispatch2 *obj, const tjs_char *name, tjs_int &out) {
	if (!obj) return false;
	tTJSVariant v;
	if (TJS_FAILED(obj->PropGet(0, name, NULL, &v, obj))) return false;
	if (v.Type() != tvtInteger && v.Type() != tvtReal) return false;
	out = (tjs_int)(tjs_int64)v;
	return true;
}

tTJSVariant makeRect(tjs_int x, tjs_int y, tjs_int w, tjs_int h) {
	iTJSDispatch2 *d = TJSCreateDictionaryObject();
	tTJSVariant v;
	v = x; d->PropSet(TJS_MEMBERENSURE, TJS_W("x"), NULL, &v, d);
	v = y; d->PropSet(TJS_MEMBERENSURE, TJS_W("y"), NULL, &v, d);
	v = w; d->PropSet(TJS_MEMBERENSURE, TJS_W("w"), NULL, &v, d);
	v = h; d->PropSet(TJS_MEMBERENSURE, TJS_W("h"), NULL, &v, d);
	tTJSVariant r(d, d); d->Release();
	return r;
}

// Area klien = innerWidth x innerHeight di (0,0); area jendela = left/top/width/height (jatuh ke inner bila tak ada).
bool windowRect(iTJSDispatch2 *w, bool client, tTJSVariant &out) {
	tjs_int iw = 0, ih = 0;
	if (!getInt(w, TJS_W("innerWidth"), iw) || !getInt(w, TJS_W("innerHeight"), ih)) return false;
	if (client) { out = makeRect(0, 0, iw, ih); return true; }
	tjs_int l = 0, t = 0, ww = iw, hh = ih;
	getInt(w, TJS_W("left"), l); getInt(w, TJS_W("top"), t); getInt(w, TJS_W("width"), ww); getInt(w, TJS_W("height"), hh);
	out = makeRect(l, t, ww, hh);
	return true;
}

} // namespace

struct WindowExShim {
	typedef tjs_error TJS_INTF_METHOD (*Cb)(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *);

	// ---- statis
	static tjs_error TJS_INTF_METHOD getNotificationNum(tTJSVariant *r, tjs_int n, tTJSVariant **p, iTJSDispatch2 *) {
		if (n < 1) return TJS_E_BADPARAMCOUNT;
		if (p[0]->Type() == tvtInteger) { if (r) *r = (tjs_int)(tjs_int64)*p[0]; return TJS_S_OK; }
		ttstr key(*p[0]); int found = -1;
		for (size_t i = 0; i < kWmCount; i++) if (key == asciiToTtstr(kWm[i].name)) { found = kWm[i].num; break; }
		if (r) *r = (tjs_int)found;
		return TJS_S_OK;
	}
	static tjs_error TJS_INTF_METHOD getNotificationName(tTJSVariant *r, tjs_int n, tTJSVariant **p, iTJSDispatch2 *) {
		if (n < 1) return TJS_E_BADPARAMCOUNT;
		tjs_int num = (tjs_int)(tjs_int64)*p[0];
		if (r) { r->Clear(); for (size_t i = 0; i < kWmCount; i++) if (kWm[i].num == num) { *r = asciiToTtstr(kWm[i].name); break; } }
		return TJS_S_OK;
	}

	// ---- instance: no-op
	static tjs_error TJS_INTF_METHOD noop(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *) { if (r) r->Clear(); return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD setMessageHook(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *) { if (r) *r = (tjs_int)1; return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD ncHitTest(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *) { if (r) *r = (tjs_int)1; return TJS_S_OK; }   // HTCLIENT

	// ---- instance: rect / monitor
	static tjs_error TJS_INTF_METHOD getClientRect(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *o) {
		tTJSVariant v; if (r) { if (windowRect(o, true, v)) *r = v; else r->Clear(); } return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD getWindowRect(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *o) {
		tTJSVariant v; if (r) { if (windowRect(o, false, v)) *r = v; else r->Clear(); } return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD getCursorPos(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *) { if (r) r->Clear(); return TJS_S_OK; }

	static tTJSVariant monitorInfo(iTJSDispatch2 *o) {
		tTJSVariant rc; if (!windowRect(o, false, rc)) rc = makeRect(0, 0, 0, 0);
		iTJSDispatch2 *d = TJSCreateDictionaryObject();
		tTJSVariant v;
		v = (tjs_int)1; d->PropSet(TJS_MEMBERENSURE, TJS_W("primary"), NULL, &v, d);
		d->PropSet(TJS_MEMBERENSURE, TJS_W("monitor"), NULL, &rc, d);
		d->PropSet(TJS_MEMBERENSURE, TJS_W("work"), NULL, &rc, d);
		d->PropSet(TJS_MEMBERENSURE, TJS_W("intersect"), NULL, &rc, d);
		tTJSVariant r(d, d); d->Release();
		return r;
	}
	static tjs_error TJS_INTF_METHOD getMonitorInfo(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *o) { if (r) *r = monitorInfo(o); return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD getDisplayMonitors(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *o) {
		if (r) {
			iTJSDispatch2 *a = TJSCreateArrayObject();
			tTJSVariant m = monitorInfo(o); a->PropSetByNum(TJS_MEMBERENSURE, 0, &m, a);
			*r = tTJSVariant(a, a); a->Release();
		}
		return TJS_S_OK;
	}

	// ---- properti
	static tjs_error TJS_INTF_METHOD getFalse(tTJSVariant *r, tjs_int, tTJSVariant **, iTJSDispatch2 *) { if (r) *r = (tjs_int)0; return TJS_S_OK; }
	static tjs_error TJS_INTF_METHOD setIgnore(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *) { return TJS_S_OK; }
};

NCB_ATTACH_CLASS(WindowExShim, Window) {
	RawCallback(TJS_W("getNotificationNum"),  &WindowExShim::getNotificationNum,  TJS_STATICMEMBER);
	RawCallback(TJS_W("getNotificationName"), &WindowExShim::getNotificationName, TJS_STATICMEMBER);
	RawCallback(TJS_W("registerExEvent"),     &WindowExShim::noop,                0);
	RawCallback(TJS_W("setMessageHook"),      &WindowExShim::setMessageHook,      0);
	RawCallback(TJS_W("setWindowIcon"),       &WindowExShim::noop,                0);
	RawCallback(TJS_W("resetWindowIcon"),     &WindowExShim::noop,                0);
	RawCallback(TJS_W("focusMenuByKey"),      &WindowExShim::noop,                0);
	RawCallback(TJS_W("showRestore"),         &WindowExShim::noop,                0);
	RawCallback(TJS_W("ncHitTest"),           &WindowExShim::ncHitTest,           0);
	RawCallback(TJS_W("getClientRect"),       &WindowExShim::getClientRect,       0);
	RawCallback(TJS_W("getWindowRect"),       &WindowExShim::getWindowRect,       0);
	RawCallback(TJS_W("getNormalRect"),       &WindowExShim::getWindowRect,       0);
	RawCallback(TJS_W("getCursorPos"),        &WindowExShim::getCursorPos,        0);
	RawCallback(TJS_W("getMonitorInfo"),      &WindowExShim::getMonitorInfo,      0);
	RawCallback(TJS_W("getDisplayMonitors"),  &WindowExShim::getDisplayMonitors,  0);
	NCB_PROPERTY_RAW_CALLBACK(maximized, &WindowExShim::getFalse, &WindowExShim::setIgnore, 0);
	NCB_PROPERTY_RAW_CALLBACK(disableResize, &WindowExShim::getFalse, &WindowExShim::setIgnore, 0);
	NCB_PROPERTY_RAW_CALLBACK(exSystemMenu, &WindowExShim::getFalse, &WindowExShim::setIgnore, 0);
	Variant(TJS_W("nchtCaption"),  (tjs_int)2);
	Variant(TJS_W("nchtSysMenu"),  (tjs_int)3);
	Variant(TJS_W("nchtMenu"),     (tjs_int)5);
	Variant(TJS_W("nchtMinButton"),(tjs_int)8);
	Variant(TJS_W("nchtMaxButton"),(tjs_int)9);
	Variant(TJS_W("nchtClient"),   (tjs_int)1);
}

struct MenuItemExShim {};
NCB_ATTACH_CLASS(MenuItemExShim, MenuItem) {
	NCB_PROPERTY_RAW_CALLBACK(rightJustify, &WindowExShim::getFalse, &WindowExShim::setIgnore, 0);
}
