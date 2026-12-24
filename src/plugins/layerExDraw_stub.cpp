// layerExDraw_stub.cpp -- [k2-S27] pengganti SEBAGIAN layerExDraw.dll (GdiPlus), untuk garis penghubung flowchart (scnchart_ui.tjs).
// Tanpa ini makeLineParam gagal ("GdiPlus does not exist") dan tombol chapter tidak dibuat.
// Hanya garis dan kotak (memakai Layer.fillRect). Busur diabaikan, bezier digambar lurus, gambar minimap diabaikan.
#include "ncbind/ncbind.hpp"
#include "ScriptMgnIntf.h"

#define NCB_MODULE_NAME TJS_W("layerExDraw.dll")

static const tjs_char *const K2_GDIPLUS =
TJS_W("class K2GdiAppearance {")
TJS_W("  var pens, brushes;")
TJS_W("  function K2GdiAppearance() { pens = []; brushes = []; }")
TJS_W("  function clear() { pens.clear(); brushes.clear(); }")
TJS_W("  function addPen(color, w = 1, ox = 0, oy = 0) {")
TJS_W("    if (typeof w == 'Object') w = typeof w.width != 'undefined' ? w.width : 1;")
TJS_W("    pens.add(%[color:color, width:w, ox:ox, oy:oy]); }")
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
TJS_W("class K2GdiMatrix { function K2GdiMatrix(a*) {} }")
TJS_W("function k2gdiSeg(app, x1, y1, x2, y2) {")
TJS_W("  for (var i = 0; i < app.pens.count; i++) {")
TJS_W("    var p = app.pens[i]; if (typeof p.color != 'Integer') continue;")
TJS_W("    var w = int(p.width); if (w < 1) w = 1;")
TJS_W("    var ax = x1 + p.ox - w/2, ay = y1 + p.oy - w/2, bx = x2 + p.ox - w/2, by = y2 + p.oy - w/2;")
TJS_W("    var dx = bx - ax, dy = by - ay;")
TJS_W("    if (dx == 0 || dy == 0) {")
TJS_W("      this.fillRect(int(Math.min(ax, bx)), int(Math.min(ay, by)), int(Math.abs(dx)) + w, int(Math.abs(dy)) + w, p.color);")
TJS_W("    } else {")
TJS_W("      var n = int(Math.max(Math.abs(dx), Math.abs(dy))) \\ w + 1;")
TJS_W("      for (var k = 0; k <= n; k++) this.fillRect(int(ax + dx*k/n), int(ay + dy*k/n), w, w, p.color);")
TJS_W("    }")
TJS_W("  }")
TJS_W("}")
TJS_W("function k2gdiPath(app, path) { for (var i = 0; i < path.segs.count; i++) { var s = path.segs[i]; (global.k2gdiSeg incontextof this)(app, s[0], s[1], s[2], s[3]); } }")
TJS_W("function k2gdiLine(app, x1, y1, x2, y2) { (global.k2gdiSeg incontextof this)(app, x1, y1, x2, y2); }")
// skrip mengirim titik sebagai pasangan [[x,y],...] (scnchart_ui.tjs); bentuk deret angka juga diterima
TJS_W("function k2gdiFlat(p) { if (p.count == 0 || typeof p[0] != 'Object') return p; var f = []; for (var i = 0; i < p.count; i++) { f.add(p[i][0]); f.add(p[i][1]); } return f; }")
TJS_W("function k2gdiLines(app, p) { var f = k2gdiFlat(p); for (var i = 3; i < f.count; i += 2) (global.k2gdiSeg incontextof this)(app, f[i-3], f[i-2], f[i-1], f[i]); }")
TJS_W("function k2gdiBezier(app, x1, y1, a, b, c, d, x2, y2) { (global.k2gdiSeg incontextof this)(app, x1, y1, x2, y2); }")
TJS_W("function k2gdiRect(app, x, y, w, h) {")
TJS_W("  for (var i = 0; i < app.brushes.count; i++) { var b = app.brushes[i]; if (typeof b.color == 'Integer') this.fillRect(int(x + b.ox), int(y + b.oy), int(w), int(h), b.color); }")
TJS_W("  (global.k2gdiLines incontextof this)(app, [x,y, x+w,y, x+w,y+h, x,y+h, x,y]); }")
TJS_W("function k2gdiNop(a*) {}")
TJS_W("var GdiPlus = %[ Appearance:K2GdiAppearance, Path:K2GdiPath, Matrix:K2GdiMatrix, LineCapRound:2, LineJoinRound:2 ];")
TJS_W("Layer.drawPath = k2gdiPath; Layer.drawLine = k2gdiLine; Layer.drawLines = k2gdiLines; Layer.drawBezier = k2gdiBezier;")
TJS_W("Layer.drawRectangle = k2gdiRect; Layer.drawArc = k2gdiNop; Layer.drawImageStretch = k2gdiNop;")
TJS_W("Layer.resetTransform = k2gdiNop; Layer.setTransform = k2gdiNop; Layer.getRecordImage = k2gdiNop;");

static void k2RegisterGdiPlus() { TVPExecuteScript(ttstr(K2_GDIPLUS)); }
NCB_PRE_REGIST_CALLBACK(k2RegisterGdiPlus);
