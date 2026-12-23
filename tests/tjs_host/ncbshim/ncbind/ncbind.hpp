// Tiruan minimal ncbind untuk uji host textrender_stub.cpp (bukan ncbind asli).
#pragma once
#include "tjsCommHead.h"
#include "tjs.h"
#include <map>
#include <string>
using namespace TJS;
typedef tjs_error (TJS_INTF_METHOD *RawFn)(tTJSVariant *, tjs_int, tTJSVariant **, iTJSDispatch2 *);
struct ShimM : tTJSDispatch { RawFn f; ShimM(RawFn f) : f(f) {}
	tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32, const tjs_char *n, tjs_uint32 *, tTJSVariant *r, tjs_int c, tTJSVariant **p, iTJSDispatch2 *o) override { return n ? TJS_E_MEMBERNOTFOUND : f(r, c, p, o); } };
struct ShimP : tTJSDispatch { RawFn g, s; ShimP(RawFn g, RawFn s) : g(g), s(s) {}
	tjs_error TJS_INTF_METHOD PropGet(tjs_uint32, const tjs_char *n, tjs_uint32 *, tTJSVariant *r, iTJSDispatch2 *o) override { return n ? TJS_E_MEMBERNOTFOUND : g(r, 0, NULL, o); }
	tjs_error TJS_INTF_METHOD PropSet(tjs_uint32, const tjs_char *n, tjs_uint32 *, const tTJSVariant *v, iTJSDispatch2 *o) override { if (n) return TJS_E_MEMBERNOTFOUND; tTJSVariant x(*v), *a[1] = { &x }; return s(NULL, 1, a, o); } };
template <class T> struct ncbInstanceAdaptor {
	static std::map<iTJSDispatch2 *, T *> &m() { static std::map<iTJSDispatch2 *, T *> x; return x; }
	static T *GetNativeInstance(iTJSDispatch2 *o) { auto i = m().find(o); return i == m().end() ? NULL : i->second; } };
template <class T> struct ShimClass : tTJSDispatch {
	std::map<std::basic_string<tjs_char>, iTJSDispatch2 *> mem; std::basic_string<tjs_char> self;
	tjs_error (TJS_INTF_METHOD *fac)(T **, tjs_int, tTJSVariant **, iTJSDispatch2 *) = NULL;
	void Factory(tjs_error (TJS_INTF_METHOD *f)(T **, tjs_int, tTJSVariant **, iTJSDispatch2 *)) { fac = f; }
	void RawCallback(const tjs_char *n, RawFn f, int) { mem[n] = new ShimM(f); }
	void RawCallback(const tjs_char *n, RawFn g, RawFn s, int) { mem[n] = new ShimP(g, s); }
	tjs_error TJS_INTF_METHOD FuncCall(tjs_uint32 fl, const tjs_char *n, tjs_uint32 *h, tTJSVariant *r, tjs_int c, tTJSVariant **p, iTJSDispatch2 *o) override {
		if (n && std::basic_string<tjs_char>(n) != self) { auto i = mem.find(n); return i == mem.end() ? TJS_E_MEMBERNOTFOUND : i->second->FuncCall(fl, NULL, NULL, r, c, p, o); }
		if (n) { T *t = NULL; fac(&t, c, p, o); ncbInstanceAdaptor<T>::m()[o] = t; return TJS_S_OK; }   // konstruktor
		for (auto &e : mem) { tTJSVariant v(e.second, (iTJSDispatch2 *)NULL); o->PropSet(TJS_MEMBERENSURE | TJS_IGNOREPROP, e.first.c_str(), NULL, &v, o); }
		return TJS_S_OK; }
	tjs_error TJS_INTF_METHOD PropGet(tjs_uint32 fl, const tjs_char *n, tjs_uint32 *h, tTJSVariant *r, iTJSDispatch2 *o) override {
		if (!n) return TJS_E_NOTIMPL; auto i = mem.find(n); if (i == mem.end()) return TJS_E_MEMBERNOTFOUND;
		if (dynamic_cast<ShimP *>(i->second)) return i->second->PropGet(fl, NULL, NULL, r, o);
		if (r) *r = tTJSVariant(i->second, (iTJSDispatch2 *)NULL); return TJS_S_OK; }
};
void shimRegister(const tjs_char *, iTJSDispatch2 *);
#define NCB_REGISTER_CLASS_DIFFER(name, cls) \
	struct Reg_##name : ShimClass<cls> { void reg(); }; \
	iTJSDispatch2 *shim_##name() { Reg_##name *c = new Reg_##name(); c->self = TJS_W(#name); c->reg(); return c; } \
	void Reg_##name::reg()
