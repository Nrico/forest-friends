// Tiny software renderer (copied from the wolf firmware, plus gAlpha / gForceMip): p5-style matrix stack, affine bilinear sprite blitter, AA primitives.
// Portable (no Arduino deps) so the same code runs on the ESP32-S3 and in the host preview harness.
#pragma once
#include <stdint.h>
#include <math.h>
#include "assets.h"

#ifndef SCR_WD
#define SCR_WD 128
#endif
#ifndef SCR_HT
#define SCR_HT 128
#endif
constexpr int SCR_W = SCR_WD, SCR_H = SCR_HT;      // logical render size (the CYD renders 160x120 and pixel-doubles to 320x240)

struct Mat { float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; };   // x' = a x + c y + e ; y' = b x + d y + f

extern uint16_t* gFB;      // SCR_W*SCR_H RGB565 (native byte order)
extern float gShade;       // 1 = untouched, <1 darkens sprites (far limbs)
extern int gTint[3];       // per-channel sprite multiplier, 256 = untouched (night/dusk colour grading)
extern int gAlpha;         // 256 = opaque, sprite opacity multiplier
extern int gForceMip;      // -1 = pick by scale, 0/1 = always that mip

void gBegin(uint16_t* fb);
void gPush();
void gPop();
void gSetMatrix(const Mat& m);
const Mat& gMatrix();
void gTranslate(float x, float y);
void gRotate(float r);
void gScale(float sx, float sy);

void gImage(SpriteId id, float dx, float dy);                      // draw at native (sheet) size
void gImageRect(SpriteId id, float dx, float dy, float dw, float dh, float sx, float sy, float sw, float sh);
void gEllipse(float cx, float cy, float rx, float ry, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void gLine(float x0, float y0, float x1, float y1, float w, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void gPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void gTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t r, uint8_t g, uint8_t b, uint8_t a);

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) { return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)); }
