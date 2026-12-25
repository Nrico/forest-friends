#include "gfx.h"
#pragma GCC optimize("O3")
#include <string.h>
#include <algorithm>

uint16_t* gFB = nullptr;
float gShade = 1.0f;
int gTint[3] = { 256, 256, 256 };
int gAlpha = 256;
int gForceMip = -1;

static Mat stack[24];
static int sp = 0;

void gBegin(uint16_t* fb) { gFB = fb; sp = 0; stack[0] = Mat(); gShade = 1.0f; }
void gPush() { if (sp < 23) { stack[sp + 1] = stack[sp]; sp++; } }
void gPop() { if (sp > 0) sp--; }
void gSetMatrix(const Mat& m) { stack[sp] = m; }
const Mat& gMatrix() { return stack[sp]; }
void gTranslate(float x, float y) { Mat& m = stack[sp]; m.e += m.a * x + m.c * y; m.f += m.b * x + m.d * y; }
void gRotate(float r) {
  Mat& m = stack[sp]; float c = cosf(r), s = sinf(r);
  float a = m.a * c + m.c * s, b = m.b * c + m.d * s, cc = -m.a * s + m.c * c, d = -m.b * s + m.d * c;
  m.a = a; m.b = b; m.c = cc; m.d = d;
}
void gScale(float sx, float sy) { Mat& m = stack[sp]; m.a *= sx; m.b *= sx; m.c *= sy; m.d *= sy; }

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline void blendPx(uint16_t* p, int r, int g, int b, int a) {   // r,g,b are premultiplied (0..255), a 0..255
  uint16_t d = *p;
  int dr = ((d >> 11) & 31); dr = (dr << 3) | (dr >> 2);
  int dg = ((d >> 5) & 63);  dg = (dg << 2) | (dg >> 4);
  int db = (d & 31);         db = (db << 3) | (db >> 2);
  int inv = 255 - a;
  dr = ((dr * inv * 257 + 32768) >> 16) + r;
  dg = ((dg * inv * 257 + 32768) >> 16) + g;
  db = ((db * inv * 257 + 32768) >> 16) + b;
  if (dr > 255) dr = 255; if (dg > 255) dg = 255; if (db > 255) db = 255;
  *p = (uint16_t)(((dr & 0xF8) << 8) | ((dg & 0xFC) << 3) | (db >> 3));
}

struct BBox { int x0, y0, x1, y1; };
static bool quadBox(const Mat& m, float lx0, float ly0, float lx1, float ly1, BBox& bb) {
  float xs[4] = { lx0, lx1, lx0, lx1 }, ys[4] = { ly0, ly0, ly1, ly1 };
  float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
  for (int i = 0; i < 4; i++) {
    float x = m.a * xs[i] + m.c * ys[i] + m.e, y = m.b * xs[i] + m.d * ys[i] + m.f;
    mnx = std::min(mnx, x); mxx = std::max(mxx, x); mny = std::min(mny, y); mxy = std::max(mxy, y);
  }
  bb.x0 = std::max(0, (int)floorf(mnx)); bb.y0 = std::max(0, (int)floorf(mny));
  bb.x1 = std::min(SCR_W - 1, (int)ceilf(mxx)); bb.y1 = std::min(SCR_H - 1, (int)ceilf(mxy));
  return bb.x0 <= bb.x1 && bb.y0 <= bb.y1;
}

void gImageRect(SpriteId id, float dx, float dy, float dw, float dh, float sx, float sy, float sw, float sh) {
  const Mat& m = stack[sp];
  if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
  float det = m.a * m.d - m.b * m.c;
  if (fabsf(det) < 1e-9f) return;
  BBox bb; if (!quadBox(m, dx, dy, dx + dw, dy + dh, bb)) return;
  const Sprite& sp_ = SPRITES[id];
  float ratioX = sw / dw, ratioY = sh / dh;
  float pxPerOrig = sqrtf(fabsf(det)) / sqrtf(ratioX * ratioY);
  const Mip& mp = sp_.m[gForceMip >= 0 ? gForceMip : (pxPerOrig > sp_.m[1].s * 1.4f ? 0 : 1)];
  const float ms = mp.s;
  const int mw = mp.w, mh = mp.h;
  int rx0 = clampi((int)floorf(sx * ms), 0, mw - 1), rx1 = clampi((int)ceilf((sx + sw) * ms) - 1, rx0, mw - 1);
  int ry0 = clampi((int)floorf(sy * ms), 0, mh - 1), ry1 = clampi((int)ceilf((sy + sh) * ms) - 1, ry0, mh - 1);
  float ia = m.d / det, ib = -m.b / det, ic = -m.c / det, jd = m.a / det;
  int shade = (int)(gShade * 256.0f);
  const int mr = (shade * gTint[0]) >> 8, mg = (shade * gTint[1]) >> 8, mb = (shade * gTint[2]) >> 8;
  const bool grade = mr < 256 || mg < 256 || mb < 256;
  const int ga = gAlpha;
  // fixed point (16.16) stepping: local coords for the inside-test, texel coords for sampling
  const int32_t dlx = (int32_t)(ia * 65536.0f), dly = (int32_t)(ib * 65536.0f);
  const int32_t dtu = (int32_t)(ia * ratioX * ms * 65536.0f), dtv = (int32_t)(ib * ratioY * ms * 65536.0f);
  const int32_t Lx0 = (int32_t)(dx * 65536.0f), Ly0 = (int32_t)(dy * 65536.0f), Lx1 = (int32_t)((dx + dw) * 65536.0f), Ly1 = (int32_t)((dy + dh) * 65536.0f);
  for (int y = bb.y0; y <= bb.y1; y++) {
    float py = y + 0.5f - m.f, px0 = bb.x0 + 0.5f - m.e;
    float lxf = ia * px0 + ic * py, lyf = ib * px0 + jd * py;
    int32_t lx = (int32_t)(lxf * 65536.0f), ly = (int32_t)(lyf * 65536.0f);
    int32_t tu = (int32_t)(((sx + (lxf - dx) * ratioX) * ms - 0.5f) * 65536.0f), tv = (int32_t)(((sy + (lyf - dy) * ratioY) * ms - 0.5f) * 65536.0f);
    uint16_t* row = gFB + y * SCR_W;
    for (int x = bb.x0; x <= bb.x1; x++, lx += dlx, ly += dly, tu += dtu, tv += dtv) {
      if (lx < Lx0 || ly < Ly0 || lx >= Lx1 || ly >= Ly1) continue;
      int ix = tu >> 16, iy = tv >> 16;
      int fx = (tu >> 8) & 255, fy = (tv >> 8) & 255;
      int xa = clampi(ix, rx0, rx1), xb = clampi(ix + 1, rx0, rx1), ya = clampi(iy, ry0, ry1), yb = clampi(iy + 1, ry0, ry1);
      int i00 = ya * mw + xa, i01 = ya * mw + xb, i10 = yb * mw + xa, i11 = yb * mw + xb;
      int a00 = mp.a[i00], a01 = mp.a[i01], a10 = mp.a[i10], a11 = mp.a[i11];
      if ((a00 | a01 | a10 | a11) == 0) continue;
      int w11 = (fx * fy) >> 8, w10 = fy - w11, w01 = fx - w11, w00 = 256 - fx - fy + w11;
      int A = (a00 * w00 + a01 * w01 + a10 * w10 + a11 * w11) >> 8;
      if (A <= 0) continue;
      uint16_t c00 = mp.c[i00], c01 = mp.c[i01], c10 = mp.c[i10], c11 = mp.c[i11];
      int R = (((c00 >> 11) & 31) * w00 + ((c01 >> 11) & 31) * w01 + ((c10 >> 11) & 31) * w10 + ((c11 >> 11) & 31) * w11);
      int G = (((c00 >> 5) & 63) * w00 + ((c01 >> 5) & 63) * w01 + ((c10 >> 5) & 63) * w10 + ((c11 >> 5) & 63) * w11);
      int B = ((c00 & 31) * w00 + (c01 & 31) * w01 + (c10 & 31) * w10 + (c11 & 31) * w11);
      R = (R * 263) >> 13; G = (G * 130) >> 13; B = (B * 263) >> 13;
      if (grade) { R = (R * mr) >> 8; G = (G * mg) >> 8; B = (B * mb) >> 8; }
      if (ga < 256) { R = (R * ga) >> 8; G = (G * ga) >> 8; B = (B * ga) >> 8; A = (A * ga) >> 8; if (A <= 0) continue; }
      blendPx(row + x, R, G, B, A > 255 ? 255 : A);
    }
  }
}

void gImage(SpriteId id, float dx, float dy) {
  const Sprite& s = SPRITES[id];
  gImageRect(id, dx, dy, s.ow, s.oh, 0, 0, s.ow, s.oh);
}

// ---- primitives (local space; AA by distance-field coverage) ----
void gEllipse(float cx, float cy, float rx, float ry, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  const Mat& m = stack[sp];
  float det = m.a * m.d - m.b * m.c; if (fabsf(det) < 1e-9f || rx <= 0 || ry <= 0) return;
  BBox bb; if (!quadBox(m, cx - rx, cy - ry, cx + rx, cy + ry, bb)) return;
  float ia = m.d / det, ib = -m.b / det, ic = -m.c / det, jd = m.a / det;
  float pxr = std::min(rx, ry) * sqrtf(fabsf(det));            // approx radius in pixels
  for (int y = bb.y0; y <= bb.y1; y++) {
    float py = y + 0.5f - m.f, px0 = bb.x0 + 0.5f - m.e;
    float lx = ia * px0 + ic * py, ly = ib * px0 + jd * py;
    for (int x = bb.x0; x <= bb.x1; x++, lx += ia, ly += ib) {
      float u = (lx - cx) / rx, v = (ly - cy) / ry, d = sqrtf(u * u + v * v);
      float cov = (1.0f - d) * pxr + 0.5f; if (cov <= 0) continue; if (cov > 1) cov = 1;
      int A = (int)(a * cov); if (A <= 0) continue;
      blendPx(gFB + y * SCR_W + x, r * A / 255, g * A / 255, b * A / 255, A);
    }
  }
}

void gLine(float x0, float y0, float x1, float y1, float w, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  const Mat& m = stack[sp];
  float det = m.a * m.d - m.b * m.c; if (fabsf(det) < 1e-9f) return;
  float h = w * 0.5f;
  BBox bb; if (!quadBox(m, std::min(x0, x1) - h, std::min(y0, y1) - h, std::max(x0, x1) + h, std::max(y0, y1) + h, bb)) return;
  float ia = m.d / det, ib = -m.b / det, ic = -m.c / det, jd = m.a / det, sc = sqrtf(fabsf(det));
  float dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy;
  for (int y = bb.y0; y <= bb.y1; y++) {
    float py = y + 0.5f - m.f, px0 = bb.x0 + 0.5f - m.e;
    float lx = ia * px0 + ic * py, ly = ib * px0 + jd * py;
    for (int x = bb.x0; x <= bb.x1; x++, lx += ia, ly += ib) {
      float t = L2 > 0 ? ((lx - x0) * dx + (ly - y0) * dy) / L2 : 0; t = t < 0 ? 0 : (t > 1 ? 1 : t);
      float ex = lx - (x0 + t * dx), ey = ly - (y0 + t * dy);
      float dist = sqrtf(ex * ex + ey * ey);
      float cov = (h - dist) * sc + 0.5f; if (cov <= 0) continue; if (cov > 1) cov = 1;
      int A = (int)(a * cov); if (A <= 0) continue;
      blendPx(gFB + y * SCR_W + x, r * A / 255, g * A / 255, b * A / 255, A);
    }
  }
}

void gTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  const Mat& m = stack[sp];
  float det = m.a * m.d - m.b * m.c; if (fabsf(det) < 1e-9f) return;
  BBox bb; if (!quadBox(m, std::min({x0, x1, x2}), std::min({y0, y1, y2}), std::max({x0, x1, x2}), std::max({y0, y1, y2}), bb)) return;
  float ia = m.d / det, ib = -m.b / det, ic = -m.c / det, jd = m.a / det;
  float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0); if (fabsf(area) < 1e-6f) return;
  for (int y = bb.y0; y <= bb.y1; y++) {
    float py = y + 0.5f - m.f, px0 = bb.x0 + 0.5f - m.e;
    float lx = ia * px0 + ic * py, ly = ib * px0 + jd * py;
    for (int x = bb.x0; x <= bb.x1; x++, lx += ia, ly += ib) {
      float w0 = ((x1 - lx) * (y2 - ly) - (x2 - lx) * (y1 - ly)) / area;
      float w1 = ((x2 - lx) * (y0 - ly) - (x0 - lx) * (y2 - ly)) / area;
      float w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      blendPx(gFB + y * SCR_W + x, r * a / 255, g * a / 255, b * a / 255, a);
    }
  }
}

void gPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  if ((unsigned)x >= SCR_W || (unsigned)y >= SCR_H || a == 0) return;
  blendPx(gFB + y * SCR_W + x, r * a / 255, g * a / 255, b * a / 255, a);
}
