// layerExDraw_stub.cpp -- [k2-S27] pengganti SEBAGIAN layerExDraw.dll (GdiPlus), untuk garis penghubung flowchart (scnchart_ui.tjs).
// Tanpa ini makeLineParam gagal ("GdiPlus does not exist") dan tombol chapter tidak dibuat.
// Hanya garis, kotak, panah ujung (memakai Layer.fillRect). Busur diabaikan, bezier digambar lurus.
#include "ncbind/ncbind.hpp"
#include "ScriptMgnIntf.h"
#include "layerExDraw_raster.hpp"

#define NCB_MODULE_NAME TJS_W("layerExDraw.dll")

static const tjs_char *const K2_GDIPLUS =
TJS_W("class K2GdiAppearance {")
TJS_W("  var pens, brushes;")
TJS_W("  function K2GdiAppearance() { pens = []; brushes = []; }")
TJS_W("  function clear() { pens.clear(); brushes.clear(); }")
TJS_W("  function addPen(color, w = 1, ox = 0, oy = 0) {")
TJS_W("    var cap = void; if (typeof w == 'Object') { if (typeof w.endCap != 'undefined') cap = w.endCap; w = typeof w.width != 'undefined' ? w.width : 1; }")
TJS_W("    pens.add(%[color:color, width:w, ox:ox, oy:oy, cap:cap]); }")
TJS_W("  function addBrush(color, ox = 0, oy = 0) { brushes.add(%[color:color, ox:ox, oy:oy]); }")
TJS_W("}")
TJS_W("class K2GdiPath {")
TJS_W("  var segs;")
TJS_W("  function K2GdiPath() { segs = []; }")
TJS_W("  function drawLine(x1, y1, x2, y2) { segs.add([x1, y1, x2, y2]); }")
TJS_W("  function drawLines(p) { var f = k2gdiFlat(p); for (var i = 3; i < f.count; i += 2) drawLine(f[i-3], f[i-2], f[i-1], f[i]); }")
TJS_W("  function drawBezier(x1, y1, a, b, c, d, x2, y2) { drawLine(x1, y1, x2, y2); }")
TJS_W("  function drawRectangle(x, y, w, h) { drawLines([x,y, x+w,y, x+w,y+h, x,y+h, x,y]); }")
TJS_W("  function drawArc() {} function startFigure() {} function closeFigure() {}")
TJS_W("}")
TJS_W("class K2GdiMatrix { var sx, sy, dx, dy; function K2GdiMatrix(a = 1, b = 0, c = 0, d = 1, x = 0, y = 0) { sx = a; sy = d; dx = x; dy = y; } }")
// [k2-S33] setTransform/record/getRecordImage/drawImageStretch dipakai scnchart_ui.tjs: garis direkam lalu ditempel berskala;
// minimap digambar langsung dengan matriks pengecil. Hanya skala+geser (tanpa rotasi/miring). Warna menimpa (fillRect), tidak di-blend.
TJS_W("function k2gdiFill(x, y, w, h, c) {")
TJS_W("  if (typeof this.k2m != 'undefined' && this.k2m !== void) { var m = this.k2m; x = x*m[0] + m[2]; y = y*m[1] + m[3]; w *= m[0]; h *= m[1]; }")
TJS_W("  if (typeof this.k2rec != 'undefined' && this.k2rec) { this.k2ops.add([x, y, w, h, c]); return; }")
TJS_W("  var iw = int(w + 0.5), ih = int(h + 0.5); if (iw < 1) iw = 1; if (ih < 1) ih = 1;")
TJS_W("  this.fillRect(int(Math.floor(x)), int(Math.floor(y)), iw, ih, c); }")
TJS_W("function k2gdiStroke(p, x1, y1, x2, y2) {")
TJS_W("  var w = int(p.width); if (w < 1) w = 1;")
TJS_W("  var ax = x1 + p.ox - w/2, ay = y1 + p.oy - w/2, bx = x2 + p.ox - w/2, by = y2 + p.oy - w/2;")
TJS_W("  var dx = bx - ax, dy = by - ay;")
TJS_W("  if (dx == 0 || dy == 0) (global.k2gdiFill incontextof this)(Math.min(ax, bx), Math.min(ay, by), Math.abs(dx) + w, Math.abs(dy) + w, p.color);")
TJS_W("  else { var n = int(Math.max(Math.abs(dx), Math.abs(dy))) \\ w + 1;")
TJS_W("    for (var k = 0; k <= n; k++) (global.k2gdiFill incontextof this)(ax + dx*k/n, ay + dy*k/n, w, w, p.color); } }")
// segs = daftar [x1,y1,x2,y2] satu jalur; pena luar (tepi) digambar utuh dulu. Panah terbuka di ujung jalur (satuan = lebar pena).
TJS_W("function k2gdiStrokeAll(app, segs) {")
TJS_W("  for (var i = 0; i < app.pens.count; i++) {")
TJS_W("    var p = app.pens[i]; if (typeof p.color != 'Integer' || !segs.count) continue;")
TJS_W("    for (var j = 0; j < segs.count; j++) { var s = segs[j]; (global.k2gdiStroke incontextof this)(p, s[0], s[1], s[2], s[3]); }")
TJS_W("    if (typeof p.cap != 'Object' || p.cap === null || typeof p.cap.width == 'undefined' || typeof p.cap.height == 'undefined') continue;")
TJS_W("    for (var j = segs.count - 1; j >= 0; j--) { var s = segs[j], vx = s[2] - s[0], vy = s[3] - s[1], len = Math.sqrt(vx*vx + vy*vy);")
TJS_W("      if (len <= 0) continue; vx /= len; vy /= len; var w = p.width, back = p.cap.height * w, half = p.cap.width * w / 2;")
TJS_W("      var cx = s[2] - vx*back, cy = s[3] - vy*back;")
TJS_W("      (global.k2gdiStroke incontextof this)(p, cx - vy*half, cy + vx*half, s[2], s[3]);")
TJS_W("      (global.k2gdiStroke incontextof this)(p, cx + vy*half, cy - vx*half, s[2], s[3]); break; }")
TJS_W("  } }")
TJS_W("function k2gdiPath(app, path) { (global.k2gdiStrokeAll incontextof this)(app, path.segs); }")
TJS_W("function k2gdiLine(app, x1, y1, x2, y2) { (global.k2gdiStrokeAll incontextof this)(app, [[x1, y1, x2, y2]]); }")
// skrip mengirim titik sebagai pasangan [[x,y],...] (scnchart_ui.tjs); bentuk deret angka juga diterima
TJS_W("function k2gdiFlat(p) { if (p.count == 0 || typeof p[0] != 'Object') return p; var f = []; for (var i = 0; i < p.count; i++) { f.add(p[i][0]); f.add(p[i][1]); } return f; }")
TJS_W("function k2gdiLines(app, p) { var f = k2gdiFlat(p), s = []; for (var i = 3; i < f.count; i += 2) s.add([f[i-3], f[i-2], f[i-1], f[i]]); (global.k2gdiStrokeAll incontextof this)(app, s); }")
TJS_W("function k2gdiBezier(app, x1, y1, a, b, c, d, x2, y2) { (global.k2gdiLine incontextof this)(app, x1, y1, x2, y2); }")
TJS_W("function k2gdiRect(app, x, y, w, h) {")
TJS_W("  for (var i = 0; i < app.brushes.count; i++) { var b = app.brushes[i]; if (typeof b.color == 'Integer') (global.k2gdiFill incontextof this)(x + b.ox, y + b.oy, w, h, b.color); }")
TJS_W("  (global.k2gdiLines incontextof this)(app, [x,y, x+w,y, x+w,y+h, x,y+h, x,y]); }")
TJS_W("function k2gdiSetTransform(m) { this.k2m = [m.sx, m.sy, m.dx, m.dy]; }")
TJS_W("function k2gdiResetTransform() { this.k2m = void; }")
TJS_W("property k2gdiRecord { getter { return typeof this.k2rec != 'undefined' ? this.k2rec : 0; } setter(v) { this.k2rec = v; if (v) this.k2ops = []; } }")
TJS_W("function k2gdiRecordImage() { if (typeof this.k2ops == 'undefined') return void; var r = %[ k2ops:this.k2ops ]; this.k2ops = []; return r; }")
TJS_W("function k2gdiImageStretch(dx, dy, dw, dh, img, sx, sy, sw, sh) {")
TJS_W("  if (typeof img != 'Object' || img === null || typeof img.k2ops == 'undefined' || !sw || !sh) return;")
TJS_W("  var kx = dw / sw, ky = dh / sh, ops = img.k2ops;")
TJS_W("  for (var i = 0; i < ops.count; i++) { var o = ops[i], w = int(o[2]*kx + 0.5), h = int(o[3]*ky + 0.5); if (w < 1) w = 1; if (h < 1) h = 1;")
TJS_W("    this.fillRect(int(Math.floor(dx + (o[0] - sx)*kx)), int(Math.floor(dy + (o[1] - sy)*ky)), w, h, o[4]); } }")
// [k2-S34] color picker (hsvcpick.tjs): Layer.clear, drawEllipse (pena gradasi = cincin hue), drawPolygon (kuas gradasi = segitiga).
TJS_W("function k2gdiClear(c = 0) { this.fillRect(0, 0, this.imageWidth, this.imageHeight, c); }")
TJS_W("function k2gdiEllipse(app, x, y, w, h) {")
TJS_W("  var cx = x + w/2, cy = y + h/2, r = w/2;")
TJS_W("  for (var i = 0; i < app.brushes.count; i++) { var b = app.brushes[i]; if (typeof b.color == 'Integer') (global.Layer.k2gdiRing incontextof this)(cx, cy, 0, r, [[cx, cy]], [b.color]); }")
TJS_W("  for (var i = 0; i < app.pens.count; i++) { var p = app.pens[i], hw = p.width/2;")
TJS_W("    if (typeof p.color == 'Integer') (global.Layer.k2gdiRing incontextof this)(cx + p.ox, cy + p.oy, r - hw, r + hw, [[cx, cy]], [p.color]);")
TJS_W("    else if (typeof p.color == 'Object' && typeof p.color.points != 'undefined') (global.Layer.k2gdiRing incontextof this)(cx + p.ox, cy + p.oy, r - hw, r + hw, p.color.points, p.color.surroundColors); } }")
TJS_W("function k2gdiPolygon(app, pts) {")
TJS_W("  for (var i = 0; i < app.brushes.count; i++) { var c = app.brushes[i].color;")
TJS_W("    if (typeof c == 'Object' && typeof c.surroundColors != 'undefined' && pts.count >= 3) (global.Layer.k2gdiTriangle incontextof this)(pts, c.surroundColors); }")
TJS_W("  if (pts.count) { var q = []; q.assign(pts); q.add(pts[0]); (global.k2gdiLines incontextof this)(app, q); } }")
TJS_W("function k2gdiNop(a*) {}")
TJS_W("var GdiPlus = %[ Appearance:K2GdiAppearance, Path:K2GdiPath, Matrix:K2GdiMatrix, LineCapRound:2, LineJoinRound:2, BrushTypePathGradient:3, WrapModeClamp:4 ];")
TJS_W("&Layer.drawPath = (&global.k2gdiPath) incontextof null;")
TJS_W("&Layer.drawLine = (&global.k2gdiLine) incontextof null;")
TJS_W("&Layer.drawLines = (&global.k2gdiLines) incontextof null;")
TJS_W("&Layer.drawBezier = (&global.k2gdiBezier) incontextof null;")
TJS_W("&Layer.drawRectangle = (&global.k2gdiRect) incontextof null;")
TJS_W("&Layer.drawArc = (&global.k2gdiNop) incontextof null;")
TJS_W("&Layer.drawImageStretch = (&global.k2gdiImageStretch) incontextof null;")
TJS_W("&Layer.resetTransform = (&global.k2gdiResetTransform) incontextof null;")
TJS_W("&Layer.setTransform = (&global.k2gdiSetTransform) incontextof null;")
TJS_W("&Layer.getRecordImage = (&global.k2gdiRecordImage) incontextof null;")
TJS_W("&Layer.record = (&global.k2gdiRecord) incontextof null;")
TJS_W("&Layer.clear = (&global.k2gdiClear) incontextof null;")
TJS_W("&Layer.drawEllipse = (&global.k2gdiEllipse) incontextof null;")
TJS_W("&Layer.drawPolygon = (&global.k2gdiPolygon) incontextof null;");

static bool k2LayerBuf(iTJSDispatch2 *lay, k2gdi::Buf &b) {
	if (!lay) return false;
	tTJSVariant v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("imageWidth"), NULL, &v, lay))) return false;
	b.w = (int)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("imageHeight"), NULL, &v, lay))) return false;
	b.h = (int)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("mainImageBufferForWrite"), NULL, &v, lay))) return false;
	b.p = (uint8_t *)(intptr_t)(tjs_int64)v;
	if (TJS_FAILED(lay->PropGet(0, TJS_W("mainImageBufferPitch"), NULL, &v, lay))) return false;
	b.pitch = (ptrdiff_t)(tjs_int64)v;
	return b.p && b.w > 0 && b.h > 0;
}
static tTJSVariant k2At(const tTJSVariant &arr, int i) {
	tTJSVariant v; iTJSDispatch2 *d = arr.AsObjectNoAddRef();
	if (d) d->PropGetByNum(0, i, &v, d);
	return v;
}
static int k2Count(const tTJSVariant &arr) {
	tTJSVariant v; iTJSDispatch2 *d = arr.AsObjectNoAddRef();
	if (d) d->PropGet(0, TJS_W("count"), NULL, &v, d);
	return (int)(tjs_int64)v;
}
// k2gdiRing(cx, cy, r0, r1, points, colors)
static tjs_error TJS_INTF_METHOD k2gdiRing(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	k2gdi::Buf b;
	if (n < 6 || !k2LayerBuf(objthis, b)) return TJS_S_OK;
	const double cx = (double)*p[0], cy = (double)*p[1];
	std::vector<std::pair<double, uint32_t> > st;
	const int cnt = std::min(k2Count(*p[4]), k2Count(*p[5]));
	for (int i = 0; i < cnt; i++) {
		tTJSVariant pt = k2At(*p[4], i);
		st.push_back(std::make_pair(std::atan2((double)k2At(pt, 1) - cy, (double)k2At(pt, 0) - cx), (uint32_t)(tjs_int64)k2At(*p[5], i)));
	}
	k2gdi::ring(b, cx, cy, (double)*p[2], (double)*p[3], st);
	objthis->FuncCall(0, TJS_W("update"), NULL, NULL, 0, NULL, objthis);
	return TJS_S_OK;
}
// k2gdiTriangle(points, colors)
static tjs_error TJS_INTF_METHOD k2gdiTriangle(tTJSVariant *, tjs_int n, tTJSVariant **p, iTJSDispatch2 *objthis) {
	k2gdi::Buf b;
	if (n < 2 || !k2LayerBuf(objthis, b) || k2Count(*p[0]) < 3 || k2Count(*p[1]) < 3) return TJS_S_OK;
	double xy[6]; uint32_t c[3];
	for (int i = 0; i < 3; i++) {
		tTJSVariant pt = k2At(*p[0], i);
		xy[i * 2] = (double)k2At(pt, 0); xy[i * 2 + 1] = (double)k2At(pt, 1);
		c[i] = (uint32_t)(tjs_int64)k2At(*p[1], i);
	}
	k2gdi::triangle(b, xy, c);
	objthis->FuncCall(0, TJS_W("update"), NULL, NULL, 0, NULL, objthis);
	return TJS_S_OK;
}
NCB_ATTACH_FUNCTION(k2gdiRing, Layer, k2gdiRing);
NCB_ATTACH_FUNCTION(k2gdiTriangle, Layer, k2gdiTriangle);

static void k2RegisterGdiPlus() { TVPExecuteScript(ttstr(K2_GDIPLUS)); }
NCB_PRE_REGIST_CALLBACK(k2RegisterGdiPlus);
