// Animal Friends - port of animal_friends.html (FK bone puppets) to a 128x128 screen.
// The meadow is a long world (~18000 units, the browser page showed ~1350) with groupings ("sites") along it.
// Animals keep the page's behaviours, plus resting, sleeping, jumping, travelling between sites and thought bubbles.
// A director chooses what the camera watches and for how long.
#include "meadow.h"
#include "gfx.h"
#include "rigs.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

// ============================================================ helpers
static const float TAU = 6.2831853f, D2R = 0.017453293f;
static inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static inline float damp(float c, float t, float r, float dt) { return c + (t - c) * (1 - expf(-r * dt)); }
static inline float seg(float t, float a, float b) { return clampf((t - a) / (b - a), 0, 1); }
static inline float bell(float t, float a, float b) { return (t <= a || t >= b) ? 0 : sinf(3.14159265f * (t - a) / (b - a)); }
static inline float sgn(float v) { return v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f); }
static uint32_t rs = 1;
static inline uint32_t rnext() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static inline float frand() { return (rnext() >> 8) * (1.0f / 16777216.0f); }
static inline float rnd(float a, float b) { return a + frand() * (b - a); }
static inline int irand(int n) { return (int)(frand() * n) % n; }
static inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }

// DOMMatrix-style post-multiplying transforms on a Mat
static inline void mT(Mat& m, float x, float y) { m.e += m.a * x + m.c * y; m.f += m.b * x + m.d * y; }
static inline void mR(Mat& m, float deg) {
  float r = deg * D2R, c = cosf(r), s = sinf(r);
  float a = m.a * c + m.c * s, b = m.b * c + m.d * s, cc = -m.a * s + m.c * c, d = -m.b * s + m.d * c;
  m.a = a; m.b = b; m.c = cc; m.d = d;
}
static inline void mS(Mat& m, float sx, float sy) { m.a *= sx; m.b *= sx; m.c *= sy; m.d *= sy; }
static inline Mat mMul(const Mat& p, const Mat& q) {
  Mat r; r.a = p.a * q.a + p.c * q.b; r.b = p.b * q.a + p.d * q.b; r.c = p.a * q.c + p.c * q.d; r.d = p.b * q.c + p.d * q.d;
  r.e = p.a * q.e + p.c * q.f + p.e; r.f = p.b * q.e + p.d * q.f + p.f; return r;
}
static inline void mApply(const Mat& m, float x, float y, float& ox, float& oy) { ox = m.a * x + m.c * y + m.e; oy = m.b * x + m.d * y + m.f; }

struct C3 { float r, g, b; };
static inline C3 mixc(C3 a, C3 b, float t) { return { lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t) }; }
static inline C3 mulc(C3 a, C3 m) { return { a.r * m.r, a.g * m.g, a.b * m.b }; }
static inline uint16_t c565(C3 c) { return rgb565((uint8_t)clampf(c.r, 0, 255), (uint8_t)clampf(c.g, 0, 255), (uint8_t)clampf(c.b, 0, 255)); }
static inline C3 hexc(uint32_t h) { return { (float)((h >> 16) & 255), (float)((h >> 8) & 255), (float)(h & 255) }; }

// ============================================================ world
static const float WORLD_W = 17600, GROUND = 500, LANE_H = 210, SINK = 13;
static inline float laneY(float l) { return GROUND + l * LANE_H; }
static inline float laneD(float l) { return 0.68f + 0.4f * l; }

enum Land : uint8_t { L_MEADOW, L_TREE, L_LAKE, L_ROCKS, L_FLOWERS, L_LOGS };
struct Site { float x; uint8_t land; };
static const Site SITES[] = { { 1300, L_MEADOW }, { 3200, L_TREE }, { 5100, L_LAKE }, { 7000, L_ROCKS }, { 8900, L_FLOWERS },
                              { 10700, L_TREE }, { 12500, L_LOGS }, { 14400, L_LAKE }, { 16300, L_MEADOW } };
static const int NSITES = sizeof(SITES) / sizeof(SITES[0]);
static const char* LAND_NAME[] = { "meadow", "tree", "lake", "rocks", "flowers", "logs" };

// ---- day, weather ----
static const float DAY_LEN = 600;                 // seconds for a whole day
static float dayT = 0.32f;                        // 0 midnight, .25 sunrise, .5 noon, .75 sunset
static float timeScale = 1;
enum Weather : uint8_t { W_CLEAR, W_CLOUDY, W_WINDY, W_RAIN, W_STORM };
static const char* WEATHER_NAME[] = { "clear", "cloudy", "windy", "rain", "storm" };
static uint8_t weather = W_CLEAR;
static float weatherLeft = 90, wind = 0.15f, rainAmt = 0, overcast = 0, flash = 0, nextBolt = 5;
static float dayf = 1, twil = 0;                  // daylight 0..1, twilight glow 0..1
static C3 skyTop, skyHor, lightTint;
static float T = 0, DT = 0.033f;

// ============================================================ rig slots
enum Slot { S_BODY, S_HEAD, S_NECK, S_TAIL, S_HU1, S_HL1, S_HU2, S_HL2, S_FU1, S_FL1, S_FU2, S_FL2, S_LEG1, S_LEG2,
            S_UA1, S_UA2, S_PAW1, S_PAW2, S_WING1, S_WING2, S_FOOT1, S_FOOT2, NS };
static const char* SLOTN[NS] = { "body", "head", "neck", "tail", "hu1", "hl1", "hu2", "hl2", "fu1", "fl1", "fu2", "fl2", "leg1", "leg2",
                                 "ua1", "ua2", "paw1", "paw2", "wing1", "wing2", "foot1", "foot2" };
static int8_t slotOf[KIND_COUNT][16], partOf[KIND_COUNT][NS];

struct Pose { float x, y, rot, sx, sy; bool piv; float pvx, pvy; float ang[NS], ox[NS], oy[NS], scl[NS]; };
static void poseReset(Pose& P) { memset(&P, 0, sizeof P); P.sx = P.sy = 1; for (int i = 0; i < NS; i++) P.scl[i] = 1; }
static inline void add(Pose& P, int s, float v) { P.ang[s] += v; }

// ============================================================ items (bugs, nuts, grass, bushes, butterflies)
enum IKind : uint8_t { I_ANT, I_LADYBUG, I_NUT, I_GRASS, I_BUSH, I_BUTTERFLY };
static const float SIZE[] = { 0.24f, 0.26f, 0.22f, 0.36f, 0.7f, 0.24f };
static const char* IKIND_NAME[] = { "ant", "ladybug", "nut", "grass", "bush", "butterfly" };
struct Item {
  bool used, dead; uint8_t kind, site; SpriteId img;
  float x, lane, alt, t; int8_t held, claimed;
  float bite, shake, eat, dir, speed, pause, fly, vy, rot, hx, hy;
  float tx, ta, ph, facing, rest; bool land; float lx, lalt, llane; int16_t lref;
};
static const int MAX_ITEMS = 140;
static Item items[MAX_ITEMS];
struct Later { float t; uint8_t kind, site; bool used; };
static Later laters[40];

// ============================================================ animals
enum Act : uint8_t { A_NONE, A_WALK, A_TROT, A_FLY, A_TRAVEL, A_GRAZE, A_LOOK, A_PRANCE, A_REAR, A_HEADBUTT, A_TAIL,
                     A_NIBBLE, A_STRETCH, A_BINKY, A_PECK, A_FLAP, A_SING, A_PREEN, A_JUMP, A_REST, A_SLEEP,
                     A_SEEK, A_EATBUG, A_EATNUT, A_EATGRASS, A_GRAZEAT, A_BROWSE, A_COUNT };
enum Mode : uint8_t { M_NONE, M_WALK, M_TROT, M_HOP, M_FLY };
struct ActDef { const char* name; float w[3]; float d0, d1; bool goatOnly; };   // w: quad, small, bird (0 = not offered)
static const ActDef DEFS[A_COUNT] = {
  { "none", { 0, 0, 0 }, 0, 0, false },
  { "wander", { 4, 4, 3 }, 0, 0, false },
  { "trot", { 1.2f, 0, 0 }, 0, 0, false },
  { "fly", { 0, 0, 2.2f }, 0, 0, false },
  { "travel", { 0.45f, 0.45f, 0.6f }, 0, 0, false },
  { "graze", { 3, 0, 0 }, 5, 9, false },
  { "look", { 2, 2, 0 }, 3, 5, false },
  { "prance", { 0.9f, 0, 0 }, 2.6f, 0, false },
  { "rear", { 0.6f, 0, 0 }, 2.4f, 0, false },
  { "headbutt", { 0.6f, 0, 0 }, 2.2f, 0, true },
  { "tail", { 1, 1.5f, 1 }, 1.8f, 0, false },
  { "nibble", { 0, 3, 0 }, 3.5f, 5.5f, false },
  { "stretch", { 0, 1, 0 }, 2.6f, 0, false },
  { "binky", { 0, 1, 0 }, 1.4f, 0, false },
  { "peck", { 0, 0, 3 }, 2.5f, 4, false },
  { "flap", { 0, 0, 1.5f }, 2, 0, false },
  { "sing", { 0, 0, 2 }, 3, 0, false },
  { "preen", { 0, 0, 1.5f }, 3, 0, false },
  { "jump", { 0.7f, 0.8f, 0.8f }, 1.6f, 0, false },
  { "rest", { 4, 4, 3.5f }, 8, 26, false },
  { "sleep", { 0, 0, 0 }, 20, 45, false },
  { "seek", { 0, 0, 0 }, 0, 0, false },
  { "eatbug", { 0, 0, 0 }, 2.6f, 0, false },
  { "eatnut", { 0, 0, 0 }, 5.2f, 0, false },
  { "eatgrass", { 0, 0, 0 }, 3.5f, 5, false },
  { "grazeat", { 0, 0, 0 }, 5, 8, false },
  { "browse", { 0, 0, 0 }, 5, 7, false },
};

struct Animal {
  uint8_t kind; AnimalType type; const Rig* rig;
  float x, lane, tlane, facing, alt, v, ph, t, next, target;
  uint8_t act, mode, after; float at, dur; int16_t item; float reach, cruise, hp, ft, flapPh; uint8_t said, grab, tries; bool manual;
  float wingOpen, wingTarget; int8_t home;
  Pose P; Mat M[16]; float headX, headY;
  SpriteId thIcon; float thT, thLife, nextThought;
  float closeup;                                    // director hint: interesting right now
};
static const int MAX_ANIMALS = 24;
static Animal animals[MAX_ANIMALS];
static int nAnimals = 0;
static inline float aDepth(const Animal& a) { return laneD(a.lane); }
static inline float aSc(const Animal& a) { return a.rig->scale * aDepth(a); }
static inline float aGy(const Animal& a) { return laneY(a.lane); }
static inline float aHeight(const Animal& a) { return (a.rig->foot - a.rig->top) * aSc(a); }

// ============================================================ effects (speech, notes, crumbs)
enum FxType : uint8_t { FX_TEXT, FX_NOTE, FX_CRUMB };
struct Fx { bool used; uint8_t type; uint8_t word; float x, y, vx, vy, t, life, s; };
static Fx fxs[32];
static Fx* newFx() { for (auto& f : fxs) if (!f.used) { memset(&f, 0, sizeof f); f.used = true; return &f; } return nullptr; }
static int wordIndex(const char* w) { for (int i = 0; i < WORD_COUNT; i++) if (!strcmp(WORD_TEXT[i], w)) return i; return 2; }
static void say(Animal& a, const char* txt, float s = 1) {
  Fx* f = newFx(); if (!f) return;
  f->type = FX_TEXT; f->word = (uint8_t)wordIndex(txt); f->x = a.headX + 60 * (a.type == T_SMALL ? 1 : a.facing); f->y = a.headY - 70; f->life = 1.5f; f->s = s;
}
static void note(Animal& a) {
  Fx* f = newFx(); if (!f) return;
  f->type = FX_NOTE; f->x = a.headX + a.facing * 40; f->y = a.headY - 30; f->vx = a.facing * 40 + rnd(-20, 20); f->vy = -90; f->life = 1.3f;
}
static void think(Animal& a, SpriteId icon, float life = 3.2f) { a.thIcon = icon; a.thT = 0; a.thLife = life; }

static int animalIndex(const Animal& a) { return (int)(&a - animals); }

// part point in world space (fractions of the part's sheet size)
static bool partPt(const Animal& a, int slot, float fx, float fy, float& ox, float& oy) {
  int p = partOf[a.kind][slot]; if (p < 0) return false;
  const Sprite& s = SPRITES[a.rig->parts[p].img];
  mApply(a.M[p], fx * s.ow, fy * s.oh, ox, oy); return true;
}
static const float BEAK[KIND_COUNT][2] = { { 0.48f, 0.8f }, { 0.5f, 0.72f }, { 0.5f, 0.78f }, { 0.5f, 0.86f }, { 0.16f, 0.62f }, { 0.16f, 0.6f }, { 0.42f, 0.58f }, { 0.44f, 0.56f } };
static void holdPt(const Animal& a, float& x, float& y) {
  if (a.kind == K_SQUIRREL) {
    float x1, y1, x2, y2;
    if (partPt(a, S_PAW1, 0.5f, 0.55f, x1, y1) && partPt(a, S_PAW2, 0.5f, 0.55f, x2, y2)) { x = (x1 + x2) / 2; y = (y1 + y2) / 2; return; }
  }
  if (!partPt(a, S_HEAD, BEAK[a.kind][0], BEAK[a.kind][1], x, y)) { x = a.headX; y = a.headY; }
}

// ============================================================ items: spawning
static Item* addItem(uint8_t kind, SpriteId img, float x, float lane, uint8_t site) {
  for (auto& it : items) if (!it.used) {
    memset(&it, 0, sizeof it); it.used = true; it.kind = kind; it.img = img; it.x = x; it.lane = lane; it.site = site;
    it.t = rnd(0, 10); it.held = it.claimed = -1; it.eat = -1; it.lref = -1; it.facing = 1; return &it;
  }
  return nullptr;
}
static int itemIndex(const Item* it) { return (int)(it - items); }
static float siteLo(int s) { return clampf(SITES[s].x - 850, 80, WORLD_W - 80); }
static float siteHi(int s) { return clampf(SITES[s].x + 850, 80, WORLD_W - 80); }
static void spawnBug(uint8_t kind, int site, bool fromEdge) {
  float dir = frand() < 0.5f ? -1 : 1;
  float x = fromEdge ? (dir > 0 ? siteLo(site) : siteHi(site)) : rnd(siteLo(site) + 100, siteHi(site) - 100);
  Item* it = addItem(kind, kind == I_ANT ? SPR_ANT_R1 : SPR_LB_R1, x, rnd(0.05f, 1.0f), site);
  if (!it) return;
  it->dir = dir; it->speed = kind == I_ANT ? rnd(28, 46) : rnd(18, 30);
}
static const SpriteId NUTS[] = { SPR_NUT_ACORN1, SPR_NUT_ACORN2, SPR_NUT_ACORN3, SPR_NUT_HAZEL, SPR_NUT_HAZEL2, SPR_NUT_WALNUT, SPR_NUT_CHESTNUT, SPR_NUT_ALMOND };
static void spawnNut(int site, bool drop) {
  Item* b = nullptr; int nb = 0;
  if (drop) for (auto& it : items) if (it.used && !it.dead && it.kind == I_BUSH && it.site == site && irand(++nb) == 0) b = &it;
  float x = b ? b->x + rnd(-140, 140) : rnd(siteLo(site) + 150, siteHi(site) - 150);
  float lane = b ? clampf(b->lane + rnd(0.08f, 0.3f), 0, 1.05f) : rnd(0.1f, 1);
  Item* it = addItem(I_NUT, NUTS[irand(8)], x, lane, site);
  if (it) { it->alt = drop ? 260 : 0; it->rot = rnd(-0.3f, 0.3f); }
}
static void addButterfly(int site) {
  static const SpriteId BF[] = { SPR_BF_ORANGE, SPR_BF_WHITE, SPR_BF_BLUE, SPR_BF_YELLOW };
  Item* it = addItem(I_BUTTERFLY, BF[irand(4)], rnd(siteLo(site), siteHi(site)), rnd(0, 1), site);
  if (!it) return;
  it->alt = rnd(180, 420); it->tx = rnd(siteLo(site), siteHi(site)); it->ta = rnd(150, 450); it->ph = rnd(0, TAU);
}
static void later(float sec, uint8_t kind, int site) { for (auto& l : laters) if (!l.used) { l = { sec, kind, (uint8_t)site, true }; return; } }

// ============================================================ animals: actions
static float margin(const Animal& a) { return (a.rig->right - a.rig->left) * aSc(a) * 0.55f + 30; }
static void startAction(Animal& a, int act, bool manual = false);
static void endAction(Animal& a);

static int animalsNear(int site, int except) {
  int n = 0; for (int i = 0; i < nAnimals; i++) if (i != except && fabsf(animals[i].x - SITES[site].x) < 1200) n++; return n;
}

static void startAction(Animal& a, int act, bool manual) {
  if (DEFS[act].goatOnly && a.kind != K_GOAT) return;
  a.act = act; a.at = 0; a.said = a.grab = a.tries = 0; a.after = 0; a.item = -1; a.hp = a.ft = a.flapPh = 0; a.manual = manual; a.mode = M_NONE;
  const ActDef& d = DEFS[act];
  a.dur = d.d1 > d.d0 ? rnd(d.d0, d.d1) : (d.d0 > 0 ? d.d0 : 99);
  if (act == A_WALK || act == A_TROT || act == A_FLY || act == A_TRAVEL) {
    if (act == A_WALK) a.mode = a.type == T_QUAD ? M_WALK : M_HOP;
    else if (act == A_TROT) a.mode = M_TROT;
    else if (act == A_FLY) a.mode = M_FLY;
    else a.mode = a.type == T_BIRD ? M_FLY : a.type == T_QUAD ? (frand() < 0.3f ? M_TROT : M_WALK) : M_HOP;
    if (act == A_TRAVEL) {
      // another grouping, preferring quieter ones and not too far away
      int best = a.home; float bestScore = -1e9f;
      for (int s = 0; s < NSITES; s++) {
        if (s == a.home) continue;
        float dist = fabsf(SITES[s].x - a.x);
        float score = -dist * 0.0006f - animalsNear(s, animalIndex(a)) * 0.8f + rnd(0, 2.5f);
        if (score > bestScore) { bestScore = score; best = s; }
      }
      a.home = (int8_t)best; a.target = clampf(SITES[best].x + rnd(-500, 500), 150, WORLD_W - 150);
      a.tlane = rnd(0.05f, 1.0f);
      if (a.mode == M_FLY) a.cruise = rnd(220, 380);
    } else {
      const float lo = siteLo(a.home), hi = siteHi(a.home);
      const float maxd = a.mode == M_FLY ? 1100 : a.mode == M_TROT ? 800 : 600, mind = a.mode == M_WALK || a.mode == M_HOP ? 150 : 300;
      float best = -1, bestScore = -1e9f;
      for (int i = 0; i < 8; i++) {
        float tx = clampf(a.x + (frand() < 0.5f ? -1 : 1) * rnd(mind, maxd), lo, hi);
        if (fabsf(tx - a.x) < mind * 0.6f) continue;
        float room = 1e9f;
        for (int j = 0; j < nAnimals; j++) {
          const Animal& o = animals[j]; if (&o == &a) continue;
          room = fminf(room, fabsf((o.mode ? o.target : o.x) - tx) + 120 * fabsf(o.lane - a.lane));
        }
        float score = fminf(room, 2000) + rnd(0, 80);
        if (score > bestScore) { bestScore = score; best = tx; }
      }
      if (best < 0) best = clampf(a.x + (a.x < SITES[a.home].x ? 1 : -1) * rnd(mind, maxd), lo, hi);
      a.target = best; a.tlane = clampf(a.lane + rnd(-0.25f, 0.25f), 0, 1.05f);
      if (a.mode == M_FLY) a.cruise = rnd(140, 280);
    }
    a.facing = sgn(a.target - a.x) != 0 ? sgn(a.target - a.x) : a.facing;
  }
}

// --- foraging ---
static const float FORAGE[KIND_COUNT] = { 0.3f, 0.3f, 0.45f, 0.35f, 0.4f, 0.4f, 0.35f, 0.4f };   // deer goat squirrel rabbit raven magpie dove bluebird
static bool wants(const Animal& a, const Item& i) {
  if (!i.used || i.dead) return false;
  if (a.type == T_BIRD) return (i.kind == I_ANT || i.kind == I_LADYBUG) && i.held < 0 && i.claimed < 0 && i.fly <= 0;
  if (a.kind == K_SQUIRREL) return i.kind == I_NUT && i.held < 0 && i.claimed < 0 && i.alt <= 0;
  if (a.kind == K_RABBIT) return i.kind == I_GRASS && i.claimed < 0 && i.bite < 0.5f;
  return ((i.kind == I_GRASS && i.bite < 0.6f) || i.kind == I_BUSH) && i.claimed < 0;
}
static float headReach(const Animal& a) { return fminf(260, fabsf(a.headX - a.x)); }
static bool seek(Animal& a, Item& it) {
  float reach = a.type == T_SMALL ? 0 : headReach(a) * (it.kind == I_BUSH ? 0.6f : 0.9f);
  float dx = it.x - a.x, dir = sgn(dx) != 0 ? sgn(dx) : a.facing;
  uint8_t mode = a.type == T_BIRD ? (fabsf(dx) > 520 ? M_FLY : M_HOP) : a.type == T_SMALL ? M_HOP : (fabsf(dx) > 600 ? M_TROT : M_WALK);
  uint8_t after = a.type == T_BIRD ? A_EATBUG : a.kind == K_SQUIRREL ? A_EATNUT : a.kind == K_RABBIT ? A_EATGRASS : (it.kind == I_BUSH ? A_BROWSE : A_GRAZEAT);
  uint8_t tries = a.tries;
  a.act = A_SEEK; a.at = 0; a.dur = 99; a.mode = mode; a.item = (int16_t)itemIndex(&it); a.after = after; a.reach = reach; a.cruise = rnd(90, 160);
  a.hp = a.ft = a.flapPh = 0; a.said = a.grab = 0; a.tries = tries;
  a.facing = dir; a.target = it.x - dir * reach; it.claimed = (int8_t)animalIndex(a);
  if ((a.target - a.x) * dir < 25) { a.mode = M_NONE; endAction(a); }
  return true;
}
static bool tryForage(Animal& a, bool forced) {
  Item* best[2] = { nullptr, nullptr }; float bc[2] = { 1e9f, 1e9f };
  for (auto& i : items) {
    if (!wants(a, i)) continue;
    if (fabsf(i.x - a.x) > 1600) continue;
    float cost = fabsf(i.x - a.x) + 300 * fabsf(i.lane - a.lane);
    for (int j = 0; j < nAnimals; j++) { const Animal& o = animals[j]; if (&o != &a && o.alt < 1 && fabsf(o.x - i.x) < 230 && fabsf(o.lane - i.lane) < 0.35f) cost += 450; }
    if (cost < bc[0]) { bc[1] = bc[0]; best[1] = best[0]; bc[0] = cost; best[0] = &i; }
    else if (cost < bc[1]) { bc[1] = cost; best[1] = &i; }
  }
  if (!best[0]) return false;
  int pick = (!forced && best[1] && frand() < 0.5f) ? 1 : 0;
  if (!forced && bc[pick] > 1400) return false;
  a.tries = 0;
  return seek(a, *best[pick]);
}

static void finish(Animal& a) { a.act = A_NONE; a.mode = M_NONE; a.next = rnd(1.5f, 6); a.v = 0; a.item = -1; a.manual = false; }
static void endAction(Animal& a) {
  if (a.act == A_SEEK && a.after) {
    Item* it = a.item >= 0 ? &items[a.item] : nullptr;
    int me = animalIndex(a);
    if (!it || !it->used || it->dead || it->held >= 0 || (it->kind != I_GRASS && it->kind != I_BUSH && it->claimed != me)) {
      if (it && it->claimed == me) it->claimed = -1;
      finish(a); return;
    }
    if (a.type == T_BIRD && fabsf(it->x - (a.x + a.facing * a.reach)) > 70) {   // bugs keep moving: chase again a couple of times
      a.tries++;
      if (a.tries > 2) { it->claimed = -1; say(a, "?", 0.8f); think(a, SPR_ICON_SAD); finish(a); return; }
      seek(a, *it); return;
    }
    if (a.type != T_SMALL) a.facing = sgn(it->x - a.x) != 0 ? sgn(it->x - a.x) : a.facing;
    uint8_t after = a.after; int16_t keep = a.item;
    a.act = after; a.at = 0; a.mode = M_NONE; a.after = 0; a.said = a.grab = 0; a.item = keep;
    const ActDef& d = DEFS[after]; a.dur = d.d1 > d.d0 ? rnd(d.d0, d.d1) : d.d0;
    return;
  }
  if (a.item >= 0 && items[a.item].claimed == animalIndex(a)) items[a.item].claimed = -1;
  bool ate = a.act == A_EATBUG || a.act == A_EATNUT;
  finish(a);
  if (ate && frand() < 0.6f) think(a, frand() < 0.5f ? SPR_ICON_SMILE : SPR_ICON_HEART);
}

static float RF0 = 70, RF1 = -125, RH0 = -62, RH1 = 105, RY = 0.34f;   // resting legs (quads)
// ---- gaits ----
static void legSwing(Pose& P, int up, int lo, float phase, float amp, float knee, bool hock) {
  float s = sinf(TAU * phase), lift = fmaxf(0, cosf(TAU * phase));
  add(P, up, amp * s); add(P, lo, (hock ? -0.6f : -1) * knee * lift);
}
static void quadGait(Animal& a, Pose& P, bool trot) {
  float amp = trot ? 30 : 20, knee = trot ? 50 : 32, ph = a.ph;
  float o1 = 0, o2 = 0.5f, o3 = trot ? 0.5f : 0.25f, o4 = trot ? 0 : 0.75f;
  legSwing(P, S_HU1, S_HL1, ph + o1, amp, knee, true); legSwing(P, S_HU2, S_HL2, ph + o2, amp, knee, true);
  legSwing(P, S_FU1, S_FL1, ph + o3, amp, knee, false); legSwing(P, S_FU2, S_FL2, ph + o4, amp, knee, false);
  float bob = fabsf(sinf(TAU * ph * 2));
  P.y -= (trot ? 18 : 7) * bob; P.rot += (trot ? 2.5f : 1) * sinf(TAU * ph * 2);
  add(P, S_NECK, (trot ? -6 : -3) + 3 * sinf(TAU * ph * 2)); add(P, S_HEAD, 4 * sinf(TAU * ph * 2 + 1));
  add(P, S_TAIL, trot ? 20 : 8 * sinf(TAU * ph * 2));
}
static void flapWings(Animal& a, Pose& P, float ph, float k) {
  float s = sinf(ph);
  if (a.rig->fold) {
    float up = a.kind == K_BLUEBIRD ? 50 : 68;
    add(P, S_WING1, lerpf(-18, -12 - up * s, k)); add(P, S_WING2, lerpf(-22, -16 - up * 0.9f * sinf(ph - 0.5f), k));
  } else { add(P, S_WING1, (-55 - 45 * s) * k); add(P, S_WING2, (-50 - 45 * sinf(ph - 0.4f)) * k); }
}

static void moveStep(Animal& a, Pose& P, float dt) {
  float dist = (a.target - a.x) * a.facing, dir = a.facing;
  a.lane = damp(a.lane, a.tlane, 0.5f, dt);
  if (a.mode == M_WALK || a.mode == M_TROT) {
    bool trot = a.mode == M_TROT;
    float vmax = trot ? 300 : 120, stride = trot ? 330 : 190;
    a.v = damp(a.v, fmaxf(0, dist) > 30 ? vmax : 0, 3.5f, dt);
    a.x += dir * fminf(a.v * dt, fmaxf(0, dist)); a.ph = fmodf(a.ph + a.v / stride * dt, 1);
    float k = clampf(a.v / vmax, 0, 1);
    Pose Q; poseReset(Q); quadGait(a, Q, trot);
    P.y += Q.y * k; P.rot += Q.rot * k; for (int i = 0; i < NS; i++) P.ang[i] += Q.ang[i] * k;
    if (dist < 30 && a.v < 12) endAction(a);
  } else if (a.mode == M_HOP) {
    bool bird = a.type == T_BIRD, sq = a.kind == K_SQUIRREL;
    float hopLen = bird ? 0.42f : (sq ? 0.38f : 0.55f), reach = bird ? 60 : (sq ? 95 : 130), hgt = bird ? 40 : (sq ? 60 : 95);
    a.hp += dt / hopLen;
    float u = fmodf(a.hp, 1), air = sinf(3.14159265f * u);
    if (fmaxf(0, dist) > 8) a.x += dir * fminf(fmaxf(0, dist), reach / hopLen * dt);
    P.y -= hgt * air;
    float land = fmaxf(0, 1 - u * 6) + fmaxf(0, (u - 0.85f) * 6);
    if (a.type == T_SMALL) {
      P.sy *= 1 + 0.08f * air - 0.08f * land; P.sx *= 1 - 0.04f * air + 0.06f * land;
      add(P, S_LEG1, -22 * air); add(P, S_LEG2, 22 * air); add(P, S_UA1, 35 * air); add(P, S_UA2, -35 * air);
      add(P, S_TAIL, 16 * air); P.rot += dir * 5 * air;
    } else { P.rot -= 6 * air; add(P, S_FOOT1, 30 * air); add(P, S_FOOT2, 30 * air); add(P, S_TAIL, 14 * air); }
    if (fmaxf(0, dist) <= 8 && u > 0.9f) endAction(a);
  } else if (a.mode == M_FLY) {
    a.ft += dt;
    float up = smooth(seg(a.ft, 0, 0.9f));
    float remaining = fmaxf(0, dist), land = smooth(1 - clampf(remaining / 260, 0, 1));
    a.alt = a.cruise * up * (1 - land) + sinf(a.ft * 3) * 14 * up * (1 - land);
    float vx = 340 * up * (1 - 0.6f * land);
    if (remaining > 4) a.x += dir * fminf(remaining, vx * dt + 40 * dt);
    a.wingTarget = 1;
    float glide = (sinf(a.ft * 0.9f) > 0.55f && land < 0.2f && up > 0.9f) ? 1 : 0;
    a.flapPh += dt * (glide ? 2 : 13);
    flapWings(a, P, a.flapPh, glide ? 0.35f : 1);
    P.rot -= 10 * up * (1 - land); add(P, S_FOOT1, 55 * up * (1 - land * 0.8f)); add(P, S_FOOT2, 55 * up * (1 - land * 0.8f)); add(P, S_TAIL, -8 * up);
    if (remaining <= 4 && a.alt < 3) { a.alt = 0; endAction(a); }
  }
}

static void runAct(Animal& a, Pose& P, float t, float k) {
  Item* it = a.item >= 0 ? &items[a.item] : nullptr;
  const int me = animalIndex(a);
  switch (a.act) {
    case A_GRAZE: {
      float d = smooth(seg(t, 0, 0.8f)) * smooth(seg(a.dur - t, 0, 0.8f));
      add(P, S_NECK, -78 * d); P.rot -= 7 * d; add(P, S_HEAD, 28 * d + 6 * sinf(t * 9) * d * (fmodf(t, 2.4f) > 1.2f ? 1 : 0));
      add(P, S_FU1, -6 * d); add(P, S_FU2, -6 * d);
      if (fmodf(t, 2.4f) > 1.2f && fmodf(t, 0.5f) < DT) say(a, "munch", 0.6f);
    } break;
    case A_LOOK:
      if (a.type == T_QUAD) {
        float s = sgn(sinf(t * 1.4f)) * smooth(fminf(1, fabsf(sinf(t * 1.4f)) * 3));
        add(P, S_NECK, 8 * k); add(P, S_HEAD, 14 * s * k); add(P, S_TAIL, 15 * k);
      } else {
        float s = sgn(sinf(t * 1.3f)) * smooth(fminf(1, fabsf(sinf(t * 1.3f)) * 3));
        add(P, S_HEAD, 12 * s * k); P.ox[S_HEAD] += 10 * s * k; P.y -= 8 * k; P.sy = 1 + 0.03f * k;
      }
      break;
    case A_PRANCE:
      for (int i = 0; i < 3; i++) {
        float t0 = 0.15f + i * 0.8f, u = seg(t, t0, t0 + 0.6f), air = (t > t0 && t < t0 + 0.6f) ? sinf(3.14159265f * u) : 0;
        P.y -= 120 * air; add(P, S_FU1, -40 * air); add(P, S_FL1, 70 * air); add(P, S_FU2, -40 * air); add(P, S_FL2, 70 * air);
        add(P, S_HU1, 30 * air); add(P, S_HL1, -50 * air); add(P, S_HU2, 30 * air); add(P, S_HL2, -50 * air);
        P.rot += -6 * sinf(TAU * u) * air; add(P, S_TAIL, 30 * air);
      }
      a.x += a.facing * 140 * (t > 0.15f && t < 2.55f ? 1 : 0) * DT;
      break;
    case A_REAR: {
      float r = bell(t, 0.1f, 2.3f);
      P.piv = true; P.pvx = a.rig->right * 0.4f; P.pvy = a.rig->foot; P.rot += 24 * smooth(r);
      add(P, S_FU1, -55 * r); add(P, S_FL1, 80 * r); add(P, S_FU2, -45 * r); add(P, S_FL2, 80 * r);
      add(P, S_HU1, -18 * r); add(P, S_HU2, -18 * r); add(P, S_NECK, -10 * r); add(P, S_HEAD, 10 * r);
      if (t > 0.9f && !a.said) { a.said = 1; say(a, a.kind == K_GOAT ? "Maa-aa!" : "!"); }
    } break;
    case A_HEADBUTT: {
      float wind_ = smooth(seg(t, 0.1f, 0.8f)) * (1 - smooth(seg(t, 0.8f, 1.0f))), lunge = bell(t, 0.8f, 1.6f);
      add(P, S_NECK, -40 * (wind_ + lunge)); add(P, S_HEAD, 10 * wind_); P.x += 30 * wind_ - 70 * lunge; P.rot -= 4 * lunge;
      if (t > 1.15f && !a.said) { a.said = 1; say(a, "Bonk!"); }
    } break;
    case A_TAIL:
      if (a.type == T_QUAD) add(P, S_TAIL, 35 * sinf(t * 22) * k);
      else if (a.type == T_SMALL) { add(P, S_TAIL, 14 * sinf(t * 9) * k); P.rot += 2 * sinf(t * 9) * k; }
      else { add(P, S_TAIL, 18 * sinf(t * 14) * k); P.rot += 2 * sinf(t * 14) * k; }
      break;
    case A_NIBBLE: {
      add(P, S_UA1, -125 * k); add(P, S_UA2, 125 * k); add(P, S_PAW1, -40 * k); add(P, S_PAW2, 40 * k);
      float c = sinf(t * 16) * k; P.oy[S_HEAD] += 4 * c; add(P, S_HEAD, 2 * c); P.sy = 1 - 0.01f * c;
      if (fmodf(t, 1.2f) < DT) say(a, "nom", 0.6f);
    } break;
    case A_STRETCH: { float s = bell(t, 0.2f, 2.4f); add(P, S_UA1, 150 * s); add(P, S_UA2, -150 * s); P.sy = 1 + 0.06f * s; P.y -= 10 * s; add(P, S_HEAD, -4 * s); } break;
    case A_BINKY: {
      float u = seg(t, 0.15f, 1.05f), air = (t > 0.15f && t < 1.05f) ? sinf(3.14159265f * u) : 0;
      P.y -= 160 * air; P.rot += 18 * sinf(TAU * u) * air;
      add(P, S_LEG1, -25 * air); add(P, S_LEG2, 25 * air); add(P, S_UA1, 60 * air); add(P, S_UA2, -60 * air);
      P.sy = 1 + 0.08f * air - 0.1f * bell(t, 1.0f, 1.35f); P.sx = 1 + 0.08f * bell(t, 1.0f, 1.35f);
    } break;
    case A_JUMP: {                                     // a couple of happy hops in place
      for (int i = 0; i < 2; i++) {
        float t0 = 0.1f + i * 0.7f, u = seg(t, t0, t0 + 0.55f), air = (t > t0 && t < t0 + 0.55f) ? sinf(3.14159265f * u) : 0;
        float land = bell(t, t0 + 0.5f, t0 + 0.7f);
        float h = a.type == T_QUAD ? 90 : a.type == T_SMALL ? 110 : 50;
        P.y -= h * air; P.sy *= 1 + 0.06f * air - 0.08f * land; P.sx *= 1 + 0.06f * land;
        if (a.type == T_QUAD) { add(P, S_FU1, -30 * air); add(P, S_FL1, 50 * air); add(P, S_FU2, -30 * air); add(P, S_FL2, 50 * air); add(P, S_HU1, 25 * air); add(P, S_HU2, 25 * air); add(P, S_TAIL, 25 * air); }
        else if (a.type == T_SMALL) { add(P, S_LEG1, -20 * air); add(P, S_LEG2, 20 * air); add(P, S_UA1, 50 * air); add(P, S_UA2, -50 * air); }
        else { add(P, S_FOOT1, 30 * air); add(P, S_FOOT2, 30 * air); a.wingTarget = 1; flapWings(a, P, t * 14, air); }
      }
    } break;
    case A_PECK: { float pk = powf(fmaxf(0, sinf(t * 7)), 3) * k; P.rot -= (22 + 14 * pk) * k; add(P, S_HEAD, -20 * pk); add(P, S_TAIL, 12 * k); } break;
    case A_FLAP: a.wingTarget = 1; flapWings(a, P, t * 9, k); P.y -= 10 * k * fabsf(sinf(t * 9)); break;
    case A_SING: {
      add(P, S_HEAD, -12 * k + 4 * sinf(t * 12) * k); add(P, S_TAIL, 10 * sinf(t * 5) * k); P.sy = 1 + 0.02f * sinf(t * 12) * k;
      if (fmodf(t, 0.55f) < DT) note(a);
      if (t > 0.3f && !a.said) {
        a.said = 1;
        say(a, a.kind == K_RAVEN ? "Caw! Caw!" : a.kind == K_MAGPIE ? "Chak-chak!" : a.kind == K_DOVE ? "Coo-coo" : "Tweedle-ee!");
        if (frand() < 0.4f) think(a, SPR_ICON_SONG, 2.5f);
      }
    } break;
    case A_PREEN: add(P, S_HEAD, 35 * k + 8 * sinf(t * 10) * k); P.ox[S_HEAD] += 30 * k; P.oy[S_HEAD] += 18 * k; add(P, S_TAIL, 8 * k); break;
    case A_REST: case A_SLEEP: {
      // settle down for a long while; sleeping tucks the head and breathes slowly
      float d = smooth(seg(t, 0, 1.4f)) * smooth(seg(a.dur - t, 0, 1.2f));
      bool sl = a.act == A_SLEEP;
      float br = sinf(t * (sl ? 1.4f : 2.0f));
      if (a.type == T_QUAD) {
        P.y += a.rig->foot * a.rig->scale * RY * d;
        add(P, S_FU1, RF0 * d); add(P, S_FL1, RF1 * d); add(P, S_FU2, RF0 * d); add(P, S_FL2, RF1 * d);
        add(P, S_HU1, RH0 * d); add(P, S_HL1, RH1 * d); add(P, S_HU2, RH0 * d); add(P, S_HL2, RH1 * d);
        add(P, S_NECK, (sl ? -32 : -6) * d); add(P, S_HEAD, (sl ? 26 : 4 * sinf(t * 0.4f)) * d);
        P.sy *= 1 + 0.012f * br * d;
      } else if (a.type == T_SMALL) {
        P.y += 22 * d; P.sy *= 1 - 0.06f * d + 0.012f * br * d; P.sx *= 1 + 0.04f * d;
        add(P, S_UA1, -30 * d); add(P, S_UA2, 30 * d); add(P, S_HEAD, (sl ? 10 : 2 * sinf(t * 0.5f)) * d);
      } else {
        P.y += 30 * d; P.sy *= 1 + 0.02f * d + 0.015f * br * d; P.sx *= 1 + 0.06f * d;
        add(P, S_FOOT1, -20 * d); add(P, S_FOOT2, -20 * d);
        if (sl) { add(P, S_HEAD, 34 * d); P.ox[S_HEAD] += 25 * d; P.oy[S_HEAD] += 20 * d; }
      }
      if (sl && a.thLife <= 0 && fmodf(t, 7) < DT) think(a, SPR_ICON_ZZZ, 3);
    } break;
    case A_EATBUG: {
      float down = bell(t, 0.05f, 0.75f), up = smooth(seg(t, 0.7f, 1.0f));
      P.rot -= 34 * down; add(P, S_HEAD, -22 * down); add(P, S_TAIL, 18 * down);
      if (it && t > 0.45f && it->held < 0 && !it->dead) { it->held = (int8_t)me; it->claimed = (int8_t)me; a.grab = 1; }
      if (it && it->held == me) { add(P, S_HEAD, 6 * sinf(t * 16) * up); P.rot += 6 * up; }
      if (it && t > 1.9f && it->held == me) {
        it->dead = true; it->held = -1;
        static const char* W[] = { "gulp!", "yum!", "crunch!" }; say(a, W[irand(3)], 0.8f);
        later(rnd(8, 18), it->kind, it->site);
      }
      if (t > 2.0f) add(P, S_HEAD, -10 * bell(t, 2.0f, 2.6f));
    } break;
    case A_EATNUT: {
      float bend = bell(t, 0.05f, 0.9f);
      P.y += 30 * bend; P.sy *= 1 - 0.08f * bend; add(P, S_HEAD, 6 * bend); add(P, S_UA1, 20 * bend); add(P, S_UA2, -20 * bend);
      if (it && t > 0.45f && it->held < 0 && !it->dead) { it->held = (int8_t)me; it->claimed = (int8_t)me; it->eat = 0; }
      float nib = smooth(seg(t, 0.8f, 1.2f)) * smooth(seg(a.dur - t, 0, 0.4f));
      add(P, S_UA1, -118 * nib); add(P, S_UA2, 118 * nib); add(P, S_PAW1, -40 * nib); add(P, S_PAW2, 40 * nib);
      float c = sinf(t * 18) * nib; P.oy[S_HEAD] += 4 * c; add(P, S_HEAD, 2 * c);
      if (it && it->held == me && t > 1.2f) {
        it->eat = smooth(seg(t, 1.2f, 4.6f));
        if (fmodf(t, 0.9f) < DT) { Fx* f = newFx(); if (f) { f->type = FX_CRUMB; f->x = it->hx + rnd(-15, 15); f->y = it->hy + 10; f->vx = rnd(-60, 60); f->vy = rnd(-80, -20); f->life = 0.8f; } }
        if (fmodf(t, 1.6f) < DT) { static const char* W[] = { "nom", "crunch", "nom nom" }; say(a, W[irand(3)], 0.6f); }
      }
      if (it && t > 4.6f && it->held == me) { it->dead = true; it->held = -1; later(rnd(10, 25), I_NUT, it->site); }
    } break;
    case A_EATGRASS: {
      P.y += 22 * k; P.sy *= 1 - 0.06f * k; add(P, S_HEAD, 4 * k); add(P, S_UA1, -40 * k); add(P, S_UA2, 40 * k);
      float c = sinf(t * 15) * k; P.oy[S_HEAD] += 6 * fmaxf(0, c);
      if (it) { it->bite = fminf(0.85f, it->bite + DT * 0.12f * k); it->shake = 1; }
      if (fmodf(t, 1.4f) < DT) say(a, "munch", 0.6f);
    } break;
    case A_GRAZEAT: {
      float d = smooth(seg(t, 0, 0.8f)) * smooth(seg(a.dur - t, 0, 0.8f));
      add(P, S_NECK, -78 * d); P.rot -= 4 * d; add(P, S_HEAD, 28 * d + 6 * sinf(t * 9) * d * (fmodf(t, 2.4f) > 1.2f ? 1 : 0));
      add(P, S_FU1, -6 * d); add(P, S_FU2, -6 * d);
      if (it && d > 0.8f) { it->bite = fminf(0.8f, it->bite + DT * 0.09f); it->shake = 1; }
      if (fmodf(t, 2.4f) > 1.2f && fmodf(t, 0.6f) < DT) say(a, "munch", 0.6f);
    } break;
    case A_BROWSE: {
      float d = smooth(seg(t, 0, 0.7f)) * smooth(seg(a.dur - t, 0, 0.7f));
      add(P, S_NECK, -48 * d); add(P, S_HEAD, 14 * d + 7 * sinf(t * 10) * d); P.ox[S_HEAD] += -6 * sinf(t * 10) * d;
      if (it && d > 0.7f) it->shake = 1;
      if (fmodf(t, 1.8f) < DT) say(a, a.kind == K_GOAT ? (frand() < 0.5f ? "munch" : "maa!") : "munch", 0.6f);
    } break;
    default: break;
  }
}

static bool isNight() { return dayf < 0.25f; }

// pick something to think about: weather, feelings, food, other creatures, odd little things
static SpriteId pickThought(const Animal& a) {
  struct W { SpriteId s; float w; } c[40]; int n = 0;
  auto put = [&](SpriteId s, float w) { if (w > 0 && n < 40) c[n++] = { s, w }; };
  const bool night = isNight(), rain = weather == W_RAIN || weather == W_STORM;
  put(SPR_ICON_SUN, !night && weather == W_CLEAR ? 2.5f : 0);
  put(SPR_ICON_RAIN, rain ? 4 : (weather == W_CLOUDY ? 0.8f : 0));
  put(SPR_ICON_LIGHTNING, weather == W_STORM ? 3 : 0);
  put(SPR_ICON_WIND, weather == W_WINDY ? 3.5f : 0.2f);
  put(SPR_ICON_MOON, night ? 2.5f : 0);
  put(SPR_ICON_ZZZ, (a.act == A_REST || a.act == A_SLEEP) ? (night ? 3 : 1.2f) : 0);
  put(SPR_ICON_SMILE, 1.6f); put(SPR_ICON_SAD, rain ? 1 : 0.3f); put(SPR_ICON_POOP, 0.3f); put(SPR_ICON_FIRE, night ? 0.8f : 0.15f);
  put(SPR_ICON_ROCK, 0.4f); put(SPR_ICON_STICK, a.kind == K_SQUIRREL || a.kind == K_RAVEN ? 1 : 0.35f); put(SPR_ICON_LOG, 0.35f);
  put(SPR_ICON_MUSHROOM, 0.45f);
  const uint8_t land = SITES[a.home].land;
  put(SPR_ICON_LAKE, land == L_LAKE ? 2 : 0.4f); put(SPR_ICON_TREE, land == L_TREE ? 2 : (a.kind == K_SQUIRREL ? 1.2f : 0.4f));
  bool friendNear = false;
  for (int i = 0; i < nAnimals; i++) { const Animal& o = animals[i]; if (&o != &a && o.kind == a.kind && fabsf(o.x - a.x) < 700) friendNear = true; }
  put(SPR_ICON_HEART, friendNear ? 2.2f : 0.5f);
  if (a.type == T_QUAD) { put(SPR_BUSH1, 1.5f); put(SPR_GRASS2, 1.5f); put(SPR_BF_ORANGE, 1); put(SPR_RAVEN_HEAD, 0.6f); put(SPR_BLUEBIRD_HEAD, 0.5f); put(SPR_RABBIT_HEAD, 0.3f); }
  else if (a.type == T_SMALL) {
    if (a.kind == K_SQUIRREL) { put(SPR_NUT_ACORN1, 3); put(SPR_NUT_WALNUT, 1.2f); } else { put(SPR_GRASS2, 2.5f); put(SPR_GRASS5, 1); }
    put(SPR_BF_YELLOW, 1); put(SPR_DOVE_HEAD, 0.5f); put(SPR_BUSH2, 0.6f); put(SPR_DEER_HEAD, 0.3f);
  } else {
    put(SPR_ANT_R1, 2); put(SPR_LB_FRONT, 1.5f); put(SPR_BF_BLUE, 1.2f); put(SPR_ICON_WORM, 1.6f); put(SPR_DEER_HEAD, 0.7f); put(SPR_GOAT_HEAD, 0.4f);
    put(SPR_ICON_SONG, 0.8f);
  }
  float s = 0; for (int i = 0; i < n; i++) s += c[i].w;
  float r = frand() * s; for (int i = 0; i < n; i++) { r -= c[i].w; if (r <= 0) return c[i].s; }
  return SPR_ICON_SMILE;
}

static void brain(Animal& a, float dt) {
  if (a.act) return;
  a.next -= dt; if (a.next > 0) return;
  const bool rain = weather == W_RAIN || weather == W_STORM;
  if (isNight() && frand() < 0.55f) { startAction(a, A_SLEEP); return; }
  if (frand() < FORAGE[a.kind] * 0.75f && tryForage(a, false)) return;
  float w[A_COUNT], s = 0;
  for (int i = 0; i < A_COUNT; i++) {
    w[i] = DEFS[i].w[a.type];
    if (DEFS[i].goatOnly && a.kind != K_GOAT) w[i] = 0;
    if (rain && (i == A_FLY || i == A_TRAVEL || i == A_SING)) w[i] *= 0.15f;
    if (rain && (i == A_REST || i == A_PREEN)) w[i] *= 1.8f;
    if (isNight() && i != A_REST && i != A_LOOK) w[i] *= 0.3f;
    if (i == A_TRAVEL && animalsNear(a.home, animalIndex(a)) >= 4) w[i] *= 4;    // crowded: wander off
    s += w[i];
  }
  float r = frand() * s;
  for (int i = 0; i < A_COUNT; i++) { r -= w[i]; if (r <= 0 && w[i] > 0) { startAction(a, i); return; } }
  startAction(a, A_REST);
}

static void computeMats(Animal& a);

static void updateAnimal(Animal& a, float dt) {
  a.t += dt;
  Pose& P = a.P; poseReset(P);
  const float wob = 1 + wind * 0.6f;
  if (a.type == T_QUAD) {
    P.sy = 1 + 0.012f * sinf(a.t * 2); add(P, S_HEAD, 4 * sinf(a.t * 0.7f));
    add(P, S_TAIL, 6 * wob * sinf(a.t * 1.3f) + (sinf(a.t * 0.5f) > 0.96f ? 25 * sinf(a.t * 30) : 0));
  } else if (a.type == T_SMALL) {
    P.sy = 1 + 0.015f * sinf(a.t * 2.2f); add(P, S_TAIL, 4 * wob * sinf(a.t * 1.6f)); add(P, S_HEAD, 3 * sinf(a.t * 0.8f));
    add(P, S_UA1, 4 * sinf(a.t * 2.2f)); add(P, S_UA2, -4 * sinf(a.t * 2.2f));
  } else {
    P.y -= 2 * fabsf(sinf(a.t * 2.5f)); add(P, S_HEAD, 5 * sinf(a.t * 0.9f) + (sinf(a.t * 0.37f) > 0.9f ? 12 : 0)); add(P, S_TAIL, 4 * wob * sinf(a.t * 2));
  }
  a.wingTarget = 0;
  brain(a, dt);
  // lanes drift toward the item being chased; moving bugs are re-targeted every frame
  if (a.act == A_SEEK && a.item >= 0 && !items[a.item].dead) {
    Item& it = items[a.item];
    a.tlane = clampf(it.lane + (a.type == T_BIRD ? 0.02f : 0.03f), 0, 1.1f);
    if (it.kind == I_ANT || it.kind == I_LADYBUG) a.target = it.x - a.facing * a.reach;
  }
  if (a.item >= 0 && a.act != A_SEEK && a.act != A_NONE && items[a.item].kind != I_BUSH) a.lane = damp(a.lane, items[a.item].lane + 0.02f, 3, dt);
  if (a.act) {
    a.at += dt;
    if (a.mode) moveStep(a, P, dt);
    else {
      float k = smooth(seg(a.at, 0, 0.35f)) * smooth(seg(a.dur - a.at, 0, 0.4f));
      runAct(a, P, a.at, k);
      if (a.act && a.at >= a.dur) endAction(a);
    }
  }
  a.wingOpen = damp(a.wingOpen, a.wingTarget, 8, dt);
  { float mg = margin(a); a.x = clampf(a.x, mg + 100, WORLD_W - mg - 100); }
  // thoughts
  if (a.thLife > 0) { a.thT += dt; if (a.thT > a.thLife) a.thLife = 0; }
  a.nextThought -= dt;
  if (a.nextThought <= 0) { a.nextThought = rnd(14, 40); if (a.thLife <= 0 && a.alt < 1) think(a, pickThought(a)); }
  computeMats(a);
}

// part matrices in world space (the camera is applied when drawing)
static void computeMats(Animal& a) {
  const Rig& rig = *a.rig; const Pose& P = a.P;
  const float sc = aSc(a);
  Mat base; mT(base, a.x, aGy(a) + SINK * aDepth(a) - a.alt + P.y); mS(base, sc, sc);
  const float flip = rig.type == T_SMALL ? 1 : -a.facing;
  const float pvx = P.piv ? P.pvx : 0, pvy = P.piv ? P.pvy : rig.foot;
  Mat root = base;
  mT(root, P.x * flip / sc, -rig.foot); mT(root, pvx * flip, pvy); mR(root, P.rot * flip); mT(root, -pvx * flip, -pvy);
  mT(root, 0, rig.foot); mS(root, flip * P.sx, P.sy); mT(root, 0, -rig.foot);
  for (int i = 0; i < rig.nparts; i++) {        // parents always precede children? not guaranteed: resolve recursively
    a.M[i].a = 0; a.M[i].d = -12345;            // mark unresolved
  }
  for (int pass = 0; pass < rig.nparts; pass++) {
    bool all = true;
    for (int i = 0; i < rig.nparts; i++) {
      if (a.M[i].d != -12345) continue;
      const RigPart& p = rig.parts[i];
      Mat m;
      if (p.parent >= 0) { if (a.M[p.parent].d == -12345) { all = false; continue; } m = a.M[p.parent]; mT(m, p.atx, p.aty); }
      else m = root;
      int s = slotOf[a.kind][i];
      if (s >= 0) mT(m, P.ox[s], P.oy[s]);
      float r = p.rot + (s >= 0 ? P.ang[s] : 0);
      float k = (s >= 0 ? P.scl[s] : 1) * p.sc * (p.wing && rig.fold ? 0.55f + 0.45f * a.wingOpen : 1);
      mR(m, r); mS(m, k, k); mT(m, -p.pivx, -p.pivy);
      a.M[i] = m;
    }
    if (all) break;
  }
  if (!partPt(a, S_HEAD, 0.5f, 0.35f, a.headX, a.headY)) { a.headX = a.x; a.headY = aGy(a) - aHeight(a); }
}

static void addAnimal(uint8_t kind, int site) {
  if (nAnimals >= MAX_ANIMALS) return;
  Animal& a = animals[nAnimals++]; memset(&a, 0, sizeof a);
  a.kind = kind; a.rig = &RIGS[kind]; a.type = a.rig->type; a.home = (int8_t)site;
  a.x = SITES[site].x + rnd(-600, 600); a.lane = a.tlane = rnd(0.05f, 1.0f); a.facing = frand() < 0.5f ? -1 : 1;
  a.ph = frand(); a.t = rnd(0, 10); a.next = rnd(0.5f, 4); a.item = -1; a.nextThought = rnd(3, 30);
  computeMats(a);
}

// ============================================================ items: behaviour
static void updateItems(float dt) {
  for (auto& l : laters) if (l.used) {
    l.t -= dt;
    if (l.t <= 0) {
      l.used = false;
      if (l.kind == I_NUT) spawnNut(l.site, true); else spawnBug(l.kind, l.site, true);
    }
  }
  const bool rain = weather == W_RAIN || weather == W_STORM;
  for (auto& it : items) {
    if (!it.used || it.dead) continue;
    it.t += dt;
    if (it.held >= 0) { holdPt(animals[it.held], it.hx, it.hy); continue; }
    switch (it.kind) {
      case I_ANT: case I_LADYBUG: {
        if (it.claimed >= 0 && animals[it.claimed].act == A_EATBUG && animals[it.claimed].item == itemIndex(&it)) it.pause = 0.2f;
        if (it.fly > 0) {
          it.fly -= dt; float u = 1 - it.fly / 1.6f; it.alt = 90 * sinf(3.14159265f * clampf(u, 0, 1)); it.x += it.dir * 120 * dt;
          if (it.fly <= 0) it.alt = 0;
        } else if (it.pause > 0) it.pause -= dt;
        else {
          it.x += it.dir * it.speed * dt;
          it.lane = clampf(it.lane + sinf(it.t * 0.7f + it.speed) * 0.02f * dt, 0, 1.05f);
          if (frand() < dt * 0.12f) it.pause = rnd(0.8f, 2.5f);
          if (frand() < dt * 0.05f) it.dir *= -1;
          if (it.kind == I_LADYBUG && it.claimed < 0 && frand() < dt * 0.04f) it.fly = 1.6f;
        }
        if (it.x < siteLo(it.site) && it.dir < 0) it.dir = 1;
        if (it.x > siteHi(it.site) && it.dir > 0) it.dir = -1;
      } break;
      case I_NUT:
        if (it.alt > 0 || it.vy != 0) { it.vy -= 1800 * dt; it.alt += it.vy * dt; if (it.alt <= 0) { it.alt = 0; it.vy = it.vy < -250 ? -it.vy * 0.35f : 0; } }
        break;
      case I_GRASS: it.bite = fmaxf(0, it.bite - dt * 0.03f); it.shake = damp(it.shake, 0, 3, dt); break;
      case I_BUSH: it.shake = damp(it.shake, 0, 2.5f, dt); break;
      case I_BUTTERFLY: {
        if (it.land) {
          it.rest -= dt; it.x = damp(it.x, it.lx, 3, dt); it.alt = damp(it.alt, it.lalt, 3, dt); it.lane = damp(it.lane, it.llane, 3, dt);
          bool shaken = it.lref >= 0 && items[it.lref].shake > 0.3f;
          if ((it.rest <= 0 && !rain) || shaken) { it.land = false; it.tx = rnd(siteLo(it.site), siteHi(it.site)); it.ta = rnd(180, 450); }
        } else {
          it.ph += dt * 1.3f;
          float dx = it.tx - it.x, da = it.ta - it.alt;
          float sp = fabsf(dx) > 900 ? 150 : 70;                   // long journeys are flown a bit faster
          it.x += clampf(dx, -1, 1) * sp * dt + sinf(it.ph * 2.1f) * 30 * dt + wind * 40 * dt;
          it.alt += clampf(da, -1, 1) * 45 * dt + sinf(it.ph * 3.3f) * 60 * dt;
          it.alt = clampf(it.alt, 20, 700);
          if (fabsf(dx) < 30 || rain) {
            if (frand() < 0.35f || rain) {                         // settle on a bush for a while
              Item* b = nullptr; float bd = 1e9f;
              for (auto& o : items) if (o.used && !o.dead && o.kind == I_BUSH && fabsf(o.x - it.x) < bd && (rain || frand() < 0.7f)) { bd = fabsf(o.x - it.x); b = &o; }
              if (b) {
                float top = SPRITES[b->img].oh * SIZE[I_BUSH] * laneD(b->lane) * 0.82f;
                it.land = true; it.lx = b->x + rnd(-80, 80); it.lalt = top; it.llane = b->lane + 0.01f; it.lref = (int16_t)itemIndex(b); it.rest = rnd(3, 9);
                if (b->site != it.site) it.site = b->site;
              }
            } else if (frand() < 0.12f) {                           // off to another grouping
              int s = clampf(it.site + (frand() < 0.5f ? -1 : 1), 0, NSITES - 1); it.site = (uint8_t)s;
              it.tx = SITES[s].x + rnd(-500, 500); it.ta = rnd(250, 500);
            } else { it.tx = rnd(siteLo(it.site), siteHi(it.site)); it.ta = rnd(150, 450); }
          }
          it.facing = dx > 0 ? 1 : -1;
        }
      } break;
    }
  }
  for (auto& it : items) if (it.used && it.dead && it.held < 0) {
    bool claimedByEater = false;
    for (int i = 0; i < nAnimals; i++) if (animals[i].item == itemIndex(&it) && animals[i].act != A_NONE) claimedByEater = true;
    if (!claimedByEater) it.used = false;
  }
}

static void buildWorld() {
  // groupings: who lives where, and what grows there
  struct Pop { uint8_t site; uint8_t kinds[4]; uint8_t n; };
  const Pop pops[] = {
    { 0, { K_RABBIT, K_RABBIT, K_BLUEBIRD }, 3 }, { 1, { K_SQUIRREL, K_RAVEN }, 2 }, { 2, { K_DEER, K_DOVE, K_DOVE }, 3 },
    { 3, { K_GOAT, K_GOAT, K_GOAT }, 3 }, { 4, { K_BLUEBIRD, K_MAGPIE }, 2 }, { 5, { K_SQUIRREL, K_RABBIT }, 2 },
    { 6, { K_RAVEN, K_MAGPIE }, 2 }, { 7, { K_DEER, K_DOVE }, 2 }, { 8, { K_GOAT, K_RABBIT, K_BLUEBIRD }, 3 },
  };
  for (auto& p : pops) for (int i = 0; i < p.n; i++) addAnimal(p.kinds[i], p.site);
  // site: grass, bushes, nuts, ants, ladybugs, butterflies
  const uint8_t flora[NSITES][6] = {
    { 5, 1, 0, 2, 0, 1 }, { 2, 1, 2, 1, 0, 0 }, { 3, 1, 0, 0, 2, 1 }, { 2, 2, 1, 0, 0, 0 }, { 2, 2, 0, 2, 0, 4 },
    { 2, 1, 1, 0, 1, 0 }, { 2, 1, 0, 3, 1, 0 }, { 3, 1, 0, 0, 0, 2 }, { 4, 1, 2, 2, 0, 0 },
  };
  static const SpriteId BUSH[] = { SPR_BUSH1, SPR_BUSH2, SPR_BUSH3, SPR_BUSH4 };
  static const SpriteId GRASS[] = { SPR_GRASS1, SPR_GRASS2, SPR_GRASS3, SPR_GRASS4, SPR_GRASS5 };
  for (int s = 0; s < NSITES; s++) {
    for (int i = 0; i < flora[s][1]; i++) addItem(I_BUSH, BUSH[irand(4)], SITES[s].x + rnd(-650, 650), frand() < 0.75f ? rnd(-0.05f, 0.05f) : rnd(1.05f, 1.12f), s);
    for (int i = 0; i < flora[s][0]; i++) addItem(I_GRASS, GRASS[irand(5)], SITES[s].x + rnd(-700, 700), rnd(0.15f, 1.08f), s);
    for (int i = 0; i < flora[s][2]; i++) spawnNut(s, false);
    for (int i = 0; i < flora[s][3]; i++) spawnBug(I_ANT, s, false);
    for (int i = 0; i < flora[s][4]; i++) spawnBug(I_LADYBUG, s, false);
    for (int i = 0; i < flora[s][5]; i++) addButterfly(s);
  }
}

// ============================================================ camera + director
struct Cam { float x, y, z; } cam = { 1300, 420, 0.2f };
static float camTX = 1300, camTY = 420, camTZ = 0.2f;
static float zoomMul = 1;
static inline float camScreenX(float wx) { return 64 + (wx - cam.x) * cam.z; }
static inline float camScreenY(float wy) { return 64 + (wy - cam.y) * cam.z; }
static Mat camMat() { Mat m; m.a = m.d = cam.z; m.e = 64 - cam.x * cam.z; m.f = 64 - cam.y * cam.z; return m; }

enum Story : uint8_t { ST_ANIMAL, ST_BUG, ST_BUTTERFLY, ST_NUT, ST_BUSH, ST_SITE, ST_CROWD, ST_WORLD, ST_SCAN, ST_GATHER, ST_N };
static const char* STORY_NAME[] = { "animal", "bug", "butterfly", "nut", "bush", "site", "crowd", "world", "scan", "gather" };
static const float STORY_W[] = { 30, 11, 9, 3, 3, 14, 5, 5, 10, 0 };
struct Director { uint8_t st, last; int16_t subj; int8_t site; float t, dur, linger, scanX, crowdX, closeT; bool auto_; } dir = { ST_SITE, ST_SITE, -1, 0, 0, 20, 0, 0, 0, 0, true };
static float gatherIn = 420;
static float superCloseIn=180, superCloseLeft=0;
static uint32_t closeRng=1;
static float closeRandom() {closeRng^=closeRng<<13;closeRng^=closeRng>>17;closeRng^=closeRng<<5;return (closeRng&0xffffff)/16777216.f;}

static float nearW(float x) { return 1.0f / (1.0f + fabsf(x - cam.x) / 2500.0f); }
template <typename F> static int pickWeighted(int n, F weight) {
  float s = 0; for (int i = 0; i < n; i++) s += weight(i);
  if (s <= 0) return -1;
  float r = frand() * s; for (int i = 0; i < n; i++) { float w = weight(i); r -= w; if (w > 0 && r <= 0) return i; }
  return -1;
}
static int nearestSite(float x) { int b = 0; for (int s = 1; s < NSITES; s++) if (fabsf(SITES[s].x - x) < fabsf(SITES[b].x - x)) b = s; return b; }

static void startGather(int site) {
  // up to 9 animals walk, hop and fly to one place: as many friends on screen as possible
  int order[MAX_ANIMALS]; for (int i = 0; i < nAnimals; i++) order[i] = i;
  for (int i = 0; i < nAnimals; i++) for (int j = i + 1; j < nAnimals; j++)
    if (fabsf(animals[order[j]].x - SITES[site].x) < fabsf(animals[order[i]].x - SITES[site].x)) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  int n = 0;
  for (int k = 0; k < nAnimals && n < 9; k++) {
    Animal& a = animals[order[k]];
    if (fabsf(a.x - SITES[site].x) > 6000) break;
    if (a.item >= 0 && items[a.item].claimed == order[k]) items[a.item].claimed = -1;
    if (a.item >= 0 && items[a.item].held == order[k]) items[a.item].held = -1;
    startAction(a, A_TRAVEL, true);
    a.home = (int8_t)site; a.target = clampf(SITES[site].x - 400 + n * 100 + rnd(-30, 30), 150, WORLD_W - 150); a.tlane = 0.05f + 0.12f * ((n * 4) % 9);
    a.facing = sgn(a.target - a.x) != 0 ? sgn(a.target - a.x) : 1;
    if (a.mode == M_FLY) a.cruise = rnd(200, 320);
    n++;
  }
  dir.st = ST_GATHER; dir.site = (int8_t)site; dir.t = 0; dir.dur = 75; dir.linger = 0;
}

static void startStory(int st, int subj = -1) {
  superCloseLeft=0;
  dir.last = dir.st; dir.st = (uint8_t)st; dir.t = 0; dir.linger = 0; dir.subj = -1; dir.closeT = rnd(6, 14);
  switch (st) {
    case ST_ANIMAL:
      dir.subj = (int16_t)(subj >= 0 ? subj : pickWeighted(nAnimals, [](int i) { return nearW(animals[i].x) * (animals[i].act == A_SEEK ? 2.0f : 1.0f); }));
      dir.dur = rnd(25, 60); break;
    case ST_BUG: dir.subj = (int16_t)pickWeighted(MAX_ITEMS, [](int i) {
        const Item& it = items[i]; if (!it.used || it.dead || (it.kind != I_ANT && it.kind != I_LADYBUG)) return 0.0f;
        return nearW(it.x) * (it.claimed >= 0 ? 6.0f : 1.0f); });
      dir.dur = rnd(20, 45); break;
    case ST_BUTTERFLY: dir.subj = (int16_t)pickWeighted(MAX_ITEMS, [](int i) { const Item& it = items[i]; return it.used && !it.dead && it.kind == I_BUTTERFLY ? nearW(it.x) : 0.0f; });
      dir.dur = rnd(20, 40); break;
    case ST_NUT: dir.subj = (int16_t)pickWeighted(MAX_ITEMS, [](int i) { const Item& it = items[i]; return it.used && !it.dead && it.kind == I_NUT ? nearW(it.x) * (it.claimed >= 0 ? 5.0f : 1.0f) : 0.0f; });
      dir.dur = rnd(15, 30); break;
    case ST_BUSH: dir.subj = (int16_t)pickWeighted(MAX_ITEMS, [](int i) { const Item& it = items[i]; return it.used && it.kind == I_BUSH ? nearW(it.x) : 0.0f; });
      dir.dur = rnd(12, 22); break;
    case ST_SITE: dir.site = (int8_t)(subj >= 0 ? subj : pickWeighted(NSITES, [](int s) { return nearW(SITES[s].x) + 0.1f; })); dir.dur = rnd(15, 30); break;
    case ST_CROWD: {
      float best = cam.x; int bn = -1;
      for (int i = 0; i < nAnimals; i++) {
        int n = 0; for (int j = 0; j < nAnimals; j++) if (animals[j].x >= animals[i].x && animals[j].x < animals[i].x + 1800) n++;
        if (n > bn) { bn = n; best = animals[i].x + 900; }
      }
      dir.crowdX = best; dir.dur = rnd(18, 30);
    } break;
    case ST_WORLD: dir.scanX = cam.x; dir.dur = rnd(12, 20); break;
    case ST_SCAN: {
      int s;
      do { s = irand(NSITES); } while (fabsf(SITES[s].x - cam.x) < 3500 && NSITES > 2);
      dir.site = (int8_t)s; dir.scanX = cam.x; dir.dur = 120;
    } break;
    case ST_GATHER: startGather(subj >= 0 ? subj : irand(NSITES)); return;
  }
  if ((st == ST_BUG || st == ST_BUTTERFLY || st == ST_NUT || st == ST_BUSH || st == ST_ANIMAL) && dir.subj < 0) { dir.st = ST_SITE; dir.site = (int8_t)nearestSite(cam.x); dir.dur = 15; }
}
static void nextStory() {
  int st;
  do { st = pickWeighted(ST_N, [](int i) { return STORY_W[i]; }); } while (st == dir.st && st != ST_ANIMAL);
  zoomMul = 1;
  startStory(st);
}

// framing helpers: target = centre x, centre y, zoom
static void frameAnimal(const Animal& a, float& fx, float& fy, float& z) {
  float h = aHeight(a);
  z = clampf(66 / h, 0.08f, 0.7f);
  fx = a.x + (a.mode ? a.facing * h * 0.25f : 0); fy = aGy(a) - a.alt - h * 0.45f;
}
static void frameSpan(float x0, float x1, float yTop, float yBot, float& fx, float& fy, float& z, float zMax) {
  float w = fmaxf(80, x1 - x0), h = fmaxf(60, yBot - yTop);
  z = fminf(zMax, fminf(112 / w, 100 / h));
  fx = (x0 + x1) / 2; fy = (yTop + yBot) / 2;
}
static void frameRegion(float cx, float rad, float& fx, float& fy, float& z) {
  float x0 = 1e9f, x1 = -1e9f, top = GROUND - 150;
  for (int i = 0; i < nAnimals; i++) {
    const Animal& a = animals[i]; if (fabsf(a.x - cx) > rad) continue;
    x0 = fminf(x0, a.x - margin(a)); x1 = fmaxf(x1, a.x + margin(a)); top = fminf(top, aGy(a) - a.alt - aHeight(a));
  }
  if (x0 > x1) { x0 = cx - 500; x1 = cx + 500; }
  frameSpan(x0 - 60, x1 + 60, top - 40, laneY(1.15f), fx, fy, z, 0.22f);
  z = fmaxf(z, 0.035f);
}

static void director(float dt, const MeadowInput& in) {
  dir.t += dt;
  superCloseIn-=dt; superCloseLeft=fmaxf(0,superCloseLeft-dt);
  gatherIn -= dt;
  if (in.btnClick[0]) nextStory();
  if (in.btnHold[0]) startStory(ST_WORLD);
  if (in.btnHold[2]) startStory(ST_GATHER, nearestSite(cam.x));
  if (in.btnClick[2]) zoomMul = zoomMul == 1 ? 0.5f : zoomMul == 0.5f ? 2.0f : 1;
  if (in.btnClick[1] || in.btnHold[1]) {          // poke: the watched animal (or the nearest one on screen) does something
    int ai = dir.st == ST_ANIMAL ? dir.subj : -1;
    if (ai < 0) { float bd = 1e9f; for (int i = 0; i < nAnimals; i++) { float d = fabsf(animals[i].x - cam.x); if (d < bd) { bd = d; ai = i; } } }
    if (ai >= 0) {
      Animal& a = animals[ai];
      if (a.item >= 0 && items[a.item].claimed == ai) items[a.item].claimed = -1;
      if (a.item >= 0 && items[a.item].held == ai) items[a.item].held = -1;
      a.act = A_NONE; a.item = -1; a.mode = M_NONE; a.alt = 0;
      if (in.btnHold[1]) { if (!tryForage(a, true)) say(a, "?"); }
      else {
        int opts[A_COUNT], n = 0;
        for (int i = A_GRAZE; i <= A_JUMP; i++) if (DEFS[i].w[a.type] > 0 && !(DEFS[i].goatOnly && a.kind != K_GOAT)) opts[n++] = i;
        startAction(a, n ? opts[irand(n)] : A_JUMP, true);
        if (frand() < 0.5f) think(a, pickThought(a));
      }
      if (dir.st != ST_ANIMAL) startStory(ST_ANIMAL, ai);
    }
  }
  if (dir.auto_ && gatherIn <= 0) { gatherIn = rnd(500, 800); startStory(ST_GATHER, irand(NSITES)); }

  float fx = cam.x, fy = cam.y, z = cam.z;
  bool done = dir.t > dir.dur;
  switch (dir.st) {
    case ST_ANIMAL: {
      Animal& a = animals[dir.subj];
      frameAnimal(a, fx, fy, z);
      // chasing food: keep the food in the frame too
      if (a.act == A_SEEK && a.item >= 0) {
        const Item& it = items[a.item]; float h = aHeight(a);
        float x0 = fminf(a.x - h * 0.6f, it.x - 40), x1 = fmaxf(a.x + h * 0.6f, it.x + 40);
        frameSpan(x0, x1, aGy(a) - a.alt - h, laneY(fmaxf(a.lane, it.lane)) + 30, fx, fy, z, 0.7f);
      }
      // close-ups on the good bits: eating, singing, sleeping
      bool good = a.act == A_EATBUG || a.act == A_EATNUT || a.act == A_SING || a.act == A_NIBBLE || a.act == A_EATGRASS || a.act == A_SLEEP || a.act == A_BROWSE;
      if (good && dir.closeT < 0) { z *= 1.8f; fx = a.headX; fy = a.headY + 10; }
      dir.closeT -= dt; if (dir.closeT < -6) dir.closeT = rnd(4, 12);
      // A very occasional face-filling portrait during an established animal story.
      bool quiet=a.act!=A_TRAVEL && a.act!=A_SEEK && a.act!=A_JUMP && a.mode!=M_FLY;
      if(superCloseIn<=0 && dir.auto_ && zoomMul==1 && quiet && dir.t>7 && dir.dur-dir.t>8 && fabsf(a.headX-cam.x)*cam.z<90) {
        superCloseLeft=6; superCloseIn=150+closeRandom()*150;
      }
      if(superCloseLeft>0 && dir.auto_ && zoomMul==1) {
        float x0,y0,x1,y1,x2,y2;
        if(partPt(a,S_HEAD,0,0,x0,y0) && partPt(a,S_HEAD,1,0,x1,y1) && partPt(a,S_HEAD,0,1,x2,y2)) {
          float headSize=fmaxf(hypotf(x1-x0,y1-y0),hypotf(x2-x0,y2-y0));
          z=clampf(112/fmaxf(headSize,1),.25f,2.4f);
          fx=a.headX; fy=a.headY;
        }
      }
      if (a.act == A_TRAVEL && dir.t > dir.dur) dir.dur += 10;     // watch the journey to its end
    } break;
    case ST_BUG: case ST_NUT: case ST_BUTTERFLY: case ST_BUSH: {
      Item& it = items[dir.subj];
      if (!it.used || it.dead) {                  // eaten (or gone): linger a moment on the eater, then move on
        dir.linger += dt; if (dir.linger > 3.5f) done = true;
        fx = camTX; fy = camTY; z = camTZ; break;
      }
      float d = laneD(it.lane);
      float h = SPRITES[it.img].oh * SIZE[it.kind] * d;
      float x = it.held >= 0 ? it.hx : it.x, y = it.held >= 0 ? it.hy : laneY(it.lane) - it.alt - h * 0.5f;
      z = it.kind == I_BUSH ? 0.3f : it.kind == I_BUTTERFLY ? 0.45f : it.kind == I_NUT ? 0.6f : 0.75f;
      fx = x; fy = y - 10 / z;
      int c = it.held >= 0 ? it.held : it.claimed;
      if (c >= 0 && it.kind != I_BUSH) {          // a hungry visitor: frame hunter and prey together
        const Animal& a = animals[c]; float ah = aHeight(a);
        frameSpan(fminf(x, a.x - ah * 0.5f) - 30, fmaxf(x, a.x + ah * 0.5f) + 30, fminf(y, aGy(a) - a.alt - ah) - 20, fmaxf(laneY(it.lane), aGy(a)) + 20, fx, fy, z, z);
      }
      if (it.kind == I_BUSH) {                    // a bush: include whoever is visiting it
        for (auto& o : items) if (o.used && o.kind == I_BUTTERFLY && o.land && o.lref == dir.subj) { z = fminf(z, 0.3f); }
      }
    } break;
    case ST_SITE: frameRegion(SITES[dir.site].x, 1000, fx, fy, z); break;
    case ST_CROWD: {
      frameRegion(dir.crowdX, 1100, fx, fy, z);
      dir.crowdX = damp(dir.crowdX, fx, 0.3f, dt);
    } break;
    case ST_GATHER: {
      frameRegion(SITES[dir.site].x, dir.t < 20 ? 2600 : 1100, fx, fy, z);
      int going = 0;
      for (int i = 0; i < nAnimals; i++) if (animals[i].home == dir.site) { if (fabsf(animals[i].x - SITES[dir.site].x) >= 900) going++; }
      if (going > 0 && dir.t > dir.dur - 10) dir.dur += 5;
      if (dir.t > 180) done = true;
    } break;
    case ST_WORLD:
      dir.scanX = clampf(dir.scanX + 140 * dt, 3000, WORLD_W - 3000);
      fx = dir.scanX; z = 0.0105f; fy = GROUND;
      break;
    case ST_SCAN: {
      // searching: glide across the land until the next grouping comes into view
      float tx = SITES[dir.site].x, d = tx - dir.scanX;
      dir.scanX += sgn(d) * fminf(fabsf(d), 620 * dt * smooth(seg(dir.t, 0, 2)));
      fx = dir.scanX; z = 0.085f; fy = laneY(0.5f) - 330;
      if (fabsf(d) < 50 && fabsf(cam.x - tx) < 200) { startStory(ST_SITE, dir.site); dir.dur = rnd(10, 18); }
    } break;
  }
  if (done) { if (dir.auto_) nextStory(); else dir.t = 0; }
  camTX = fx; camTY = fy; camTZ = clampf(z * zoomMul, 0.009f, superCloseLeft>0?2.4f:1.2f);

  // camera: when the target is far away, back out first so the trip reads as a journey across the land
  float dx = fabsf(camTX - cam.x);
  float zWant = camTZ;
  if (dx * cam.z > 170) zWant = fminf(camTZ, fmaxf(0.009f, 150.0f / dx));
  const bool far_ = dx * cam.z > 170;
  cam.z = expf(damp(logf(cam.z), logf(zWant), far_ ? 1.6f : 1.3f, dt));
  float nx = damp(cam.x, camTX, dir.st == ST_SCAN || dir.st == ST_WORLD ? 4.0f : 1.8f, dt);
  float maxStep = 190.0f / cam.z * dt;
  cam.x += clampf(nx - cam.x, -maxStep, maxStep);
  // keep the ground on screen: at wide zooms the land sits low with the sky above
  float ty = fminf(camTY, GROUND + 300 - 52 / cam.z);
  cam.y = damp(cam.y, ty, 2.2f, dt);
}

// ============================================================ sky, weather
static void updateSky(float dt) {
  dayT = fmodf(dayT + dt / DAY_LEN, 1);
  float sunH = sinf(TAU * (dayT - 0.25f));
  dayf = smooth(clampf(sunH * 3.5f + 0.45f, 0, 1));
  twil = clampf(1 - fabsf(sunH + 0.05f) * 4.5f, 0, 1);
  weatherLeft -= dt;
  if (weatherLeft <= 0) {
    float r = frand();
    weather = r < 0.42f ? W_CLEAR : r < 0.62f ? W_CLOUDY : r < 0.78f ? W_WINDY : r < 0.94f ? W_RAIN : W_STORM;
    weatherLeft = weather == W_CLEAR ? rnd(90, 200) : weather == W_STORM ? rnd(30, 60) : rnd(45, 110);
  }
  const bool rainy = weather == W_RAIN || weather == W_STORM;
  wind = damp(wind, weather == W_WINDY ? 1.0f : weather == W_STORM ? 0.8f : weather == W_CLOUDY ? 0.3f : 0.12f, 0.3f, dt);
  rainAmt = damp(rainAmt, rainy ? (weather == W_STORM ? 1 : 0.7f) : 0, 0.5f, dt);
  overcast = damp(overcast, rainy ? 0.75f : weather == W_CLOUDY ? 0.4f : weather == W_WINDY ? 0.15f : 0, 0.4f, dt);
  flash = fmaxf(0, flash - dt * 3.5f);
  if (weather == W_STORM) { nextBolt -= dt; if (nextBolt <= 0) { flash = 1; nextBolt = rnd(4, 14); } }

  const C3 dayTop = hexc(0x9fd3e0), dayHor = hexc(0xf7ecd7), nightTop = hexc(0x0d1430), nightHor = hexc(0x2e3a63);
  const C3 duskTop = hexc(0x6f6fa8), duskHor = hexc(0xf5a878), grey = hexc(0x9aa3ab);
  skyTop = mixc(mixc(nightTop, dayTop, dayf), duskTop, twil * 0.7f);
  skyHor = mixc(mixc(nightHor, dayHor, dayf), duskHor, twil * 0.8f);
  const float ov = overcast * (0.4f + 0.6f * dayf);
  skyTop = mixc(skyTop, mulc(grey, { 0.6f + 0.4f * dayf, 0.6f + 0.4f * dayf, 0.6f + 0.4f * dayf }), ov * 0.7f);
  skyHor = mixc(skyHor, mulc(grey, { 0.6f + 0.5f * dayf, 0.6f + 0.5f * dayf, 0.6f + 0.5f * dayf }), ov * 0.6f);
  C3 tint = mixc({ 0.5f, 0.56f, 0.8f }, { 1, 1, 1 }, dayf);
  tint = mixc(tint, { 1, 0.86f, 0.74f }, twil * 0.6f);
  tint = mulc(tint, { 1 - overcast * 0.18f, 1 - overcast * 0.16f, 1 - overcast * 0.12f });
  lightTint = tint;
}

// ============================================================ drawing: backdrop
static uint16_t* FB = nullptr;

static float hillFar(float u) {
  float h = 230 + 120 * sinf(u * 0.0011f + 1) + 60 * sinf(u * 0.0031f + 2);
  float m = smooth(sinf(u * 0.00021f + 0.7f) * 2 - 0.4f);                  // mountain ranges in some parts of the world
  float tri = fabsf(fmodf(u * 0.0009f + 1000, 2) - 1), tri2 = fabsf(fmodf(u * 0.0023f + 1000.4f, 2) - 1);
  return h + m * (420 * (1 - tri) + 140 * (1 - tri2));
}
static float hillMid(float u) { return 120 + 60 * sinf(u * 0.0035f + 1) + 30 * sinf(u * 0.0097f); }
static float hillNear(float u) { return 50 + 34 * sinf(u * 0.0062f + 3) + 16 * sinf(u * 0.017f); }

static void drawBackdrop() {
  const float hy = camScreenY(GROUND);
  // sky gradient
  for (int y = 0; y < 128; y++) {
    float t = clampf((y - (hy - 150)) / 150.0f, 0, 1);
    uint16_t c = c565(mixc(skyTop, skyHor, t));
    uint16_t* row = FB + y * 128; for (int x = 0; x < 128; x++) row[x] = c;
  }
  // stars
  if (dayf < 0.6f) {
    float al = (0.6f - dayf) / 0.6f * (1 - overcast);
    for (int i = 0; i < 40; i++) {
      uint32_t h = hash32(i * 7919 + 13);
      int x = (int)((h & 1023) / 1023.0f * 160 - cam.x * cam.z * 0.02f) % 160; if (x < 0) x += 160;
      int y = (int)((h >> 10) & 127) * (int)(hy - 8) / 128;
      float tw = 0.6f + 0.4f * sinf(T * 2 + i);
      gPixel(x, y, 255, 255, 230, (uint8_t)(200 * al * tw));
    }
  }
  // sun / moon: crosses the sky with the day
  {
    float p = fmodf(dayT + 0.75f, 0.5f) / 0.5f;           // 0..1 across the sky (sun by day, moon by night)
    bool sun = dayT > 0.25f && dayT < 0.75f;
    float sx = 10 + 108 * p, sy = hy - 20 - 70 * sinf(3.14159265f * p);
    gSetMatrix(Mat());
    if (sun) {
      float al = 1 - overcast * 0.8f;
      gEllipse(sx, sy, 13, 13, 255, 240, 190, (uint8_t)(60 * al)); gEllipse(sx, sy, 7, 7, 255, 236, 150, (uint8_t)(240 * al));
    } else {
      float al = 1 - overcast * 0.7f;
      gEllipse(sx, sy, 6, 6, 240, 240, 225, (uint8_t)(230 * al));
      C3 s = mixc(skyTop, skyHor, 0.3f);
      gEllipse(sx + 3, sy - 2, 5, 5, (uint8_t)s.r, (uint8_t)s.g, (uint8_t)s.b, (uint8_t)(255 * al));
    }
  }
  // hills: three layers, each with its own (slower) zoom and parallax
  struct Layer { float k, zref, par; float (*f)(float); C3 col; };
  C3 lt = lightTint;
  auto shade = [&](C3 c, float haze) { C3 x = { c.r * lt.r, c.g * lt.g, c.b * lt.b }; return mixc(x, skyHor, haze); };
  const Layer L[3] = {
    { 0.85f, 0.07f, 0.3f, hillFar, shade(hexc(0x7f95ab), 0.3f) },
    { 0.7f, 0.09f, 0.55f, hillMid, shade(hexc(0x96bea0), 0.2f) },
    { 0.5f, 0.11f, 0.8f, hillNear, shade(hexc(0x74a380), 0.05f) },
  };
  for (int l = 0; l < 3; l++) {
    const Layer& Ly = L[l];
    float zl = cam.z * (1 - Ly.k) + Ly.zref * Ly.k;
    for (int x = 0; x < 128; x++) {
      float u = cam.x * Ly.par + (x - 64) / zl;
      float h = Ly.f(u);
      C3 c = Ly.col;
      if (l >= 1) { float au = 0.5f + 0.5f * sinf(u * 0.00037f); c = mixc(c, shade(hexc(0xb7b06e), 0.1f), au * 0.35f); }   // drier, golder stretches
      int y0 = (int)(hy - h * zl), y1 = (int)hy + 1;
      uint16_t cc = c565(c);
      int ySnow = -1;                                                       // snow caps on the high peaks only
      if (l == 0 && h > 560) ySnow = y0 + (int)((h - 560) * zl * 0.55f + (hash32((uint32_t)(u * 0.05f)) & 1));
      uint16_t sc = l == 0 ? c565(shade(hexc(0xeef2f5), 0.2f)) : cc;
      C3 dk = mixc(c, skyHor, -0.12f); uint16_t ce = c565(dk);              // a darker rim along the ridge line
      for (int y = y0 < 0 ? 0 : y0; y < y1 && y < 128; y++) FB[y * 128 + x] = y < ySnow ? sc : (y == y0 && l > 0 ? ce : cc);
    }
  }
  // ground: lighter far, richer near
  {
    C3 gFar = shade(hexc(0xb3d095), 0.08f), gNear = shade(hexc(0x98bf78), 0);
    for (int y = (int)fmaxf(0, hy); y < 128; y++) {
      float wy = cam.y + (y - 64) / cam.z;
      float t = clampf((wy - GROUND) / (LANE_H * 1.3f), 0, 1);
      uint16_t c = c565(mixc(gFar, gNear, t));
      uint16_t* row = FB + y * 128; for (int x = 0; x < 128; x++) row[x] = c;
    }
  }
}

// clouds float above the hills, drifting with the wind
static float cloudU[14], cloudAlt[14], cloudS[14];
static void drawClouds(float dt) {
  const float hy = camScreenY(GROUND), zl = cam.z * 0.15f + 0.07f * 0.85f, SPAN = 9000;
  gSetMatrix(Mat());
  C3 lt = lightTint;
  C3 cc = mixc({ 255 * lt.r, 255 * lt.g, 255 * lt.b }, { 150, 155, 165 }, overcast * 0.7f);
  int extra = (int)(overcast * 6);
  for (int i = 0; i < 8 + extra && i < 14; i++) {
    cloudU[i] += (12 + wind * 60) * dt;
    float du = fmodf(cloudU[i] - cam.x * 0.6f, SPAN); if (du < 0) du += SPAN; if (du > SPAN / 2) du -= SPAN;
    float sx = 64 + du * zl, sy = hy - cloudAlt[i] * zl, r = 70 * cloudS[i] * zl * (1 + overcast * 0.4f);
    if (sx < -4 * r || sx > 128 + 4 * r) continue;
    uint8_t al = (uint8_t)(170 + 60 * overcast);
    gEllipse(sx, sy, r * 1.5f, r * 0.5f, (uint8_t)cc.r, (uint8_t)cc.g, (uint8_t)cc.b, al);
    gEllipse(sx - r, sy + r * 0.05f, r * 0.9f, r * 0.55f, (uint8_t)cc.r, (uint8_t)cc.g, (uint8_t)cc.b, al);
    gEllipse(sx + r * 0.9f, sy, r, r * 0.6f, (uint8_t)cc.r, (uint8_t)cc.g, (uint8_t)cc.b, al);
  }
}

// landmarks at each grouping: trees, lakes, rocks, logs, flowers
static void drawLandmarks() {
  const Mat cm = camMat();
  const float vx0 = cam.x - 64 / cam.z - 900, vx1 = cam.x + 64 / cam.z + 900;
  C3 lt = lightTint;
  auto T3 = [&](uint32_t h) { C3 c = hexc(h); return C3{ c.r * lt.r, c.g * lt.g, c.b * lt.b }; };
  for (int s = 0; s < NSITES; s++) {
    float x = SITES[s].x; if (x < vx0 || x > vx1) continue;
    gSetMatrix(cm);
    switch (SITES[s].land) {
      case L_TREE: {
        float tx = x + 380, gy = GROUND - 4;
        C3 tr = T3(0x7a5534), d = T3(0x4f7d4a), m = T3(0x67985a), hl = T3(0x86b06f);
        gEllipse(tx, gy + 6, 260, 26, 40, 60, 50, 40);
        gLine(tx, gy, tx, gy - 430, 64, (uint8_t)tr.r, (uint8_t)tr.g, (uint8_t)tr.b, 255);
        gLine(tx, gy - 280, tx - 120, gy - 420, 26, (uint8_t)tr.r, (uint8_t)tr.g, (uint8_t)tr.b, 255);
        gEllipse(tx - 140, gy - 470, 190, 150, (uint8_t)d.r, (uint8_t)d.g, (uint8_t)d.b, 255);
        gEllipse(tx + 130, gy - 460, 180, 140, (uint8_t)d.r, (uint8_t)d.g, (uint8_t)d.b, 255);
        gEllipse(tx, gy - 600, 230, 170, (uint8_t)m.r, (uint8_t)m.g, (uint8_t)m.b, 255);
        gEllipse(tx - 40, gy - 440, 210, 120, (uint8_t)m.r, (uint8_t)m.g, (uint8_t)m.b, 255);
        gEllipse(tx - 60, gy - 650, 120, 80, (uint8_t)hl.r, (uint8_t)hl.g, (uint8_t)hl.b, 200);
        gEllipse(tx + 90, gy - 520, 90, 60, (uint8_t)hl.r, (uint8_t)hl.g, (uint8_t)hl.b, 170);
      } break;
      case L_LAKE: {
        C3 w = mixc(T3(0x5f9fc0), skyHor, 0.35f), rim = T3(0x7fae6e), hl = mixc(w, { 255, 255, 255 }, 0.35f);
        gEllipse(x - 150, GROUND + 22, 760, 50, (uint8_t)rim.r, (uint8_t)rim.g, (uint8_t)rim.b, 255);
        gEllipse(x - 150, GROUND + 22, 720, 40, (uint8_t)w.r, (uint8_t)w.g, (uint8_t)w.b, 255);
        float sh = sinf(T * 0.8f) * 40;
        gLine(x - 500 + sh, GROUND + 16, x - 300 + sh, GROUND + 16, 5, (uint8_t)hl.r, (uint8_t)hl.g, (uint8_t)hl.b, 200);
        gLine(x + 100 - sh, GROUND + 28, x + 330 - sh, GROUND + 28, 5, (uint8_t)hl.r, (uint8_t)hl.g, (uint8_t)hl.b, 200);
        C3 rd = T3(0x5a7d45);
        for (int i = 0; i < 7; i++) { float rx = x + 520 + i * 22, sw = sinf(T * 1.5f + i) * (6 + 20 * wind); gLine(rx, GROUND + 30, rx + sw, GROUND - 60 - (i % 3) * 25, 6, (uint8_t)rd.r, (uint8_t)rd.g, (uint8_t)rd.b, 255); }
      } break;
      case L_ROCKS: {
        C3 r1 = T3(0x8d8a86), r2 = T3(0xa8a5a0), r3 = T3(0x77746f);
        gEllipse(x + 260, GROUND + 6, 160, 95, (uint8_t)r3.r, (uint8_t)r3.g, (uint8_t)r3.b, 255);
        gEllipse(x + 250, GROUND - 10, 140, 85, (uint8_t)r1.r, (uint8_t)r1.g, (uint8_t)r1.b, 255);
        gEllipse(x + 215, GROUND - 40, 70, 35, (uint8_t)r2.r, (uint8_t)r2.g, (uint8_t)r2.b, 255);
        gEllipse(x - 380, GROUND + 14, 90, 50, (uint8_t)r1.r, (uint8_t)r1.g, (uint8_t)r1.b, 255);
        gEllipse(x - 395, GROUND, 45, 22, (uint8_t)r2.r, (uint8_t)r2.g, (uint8_t)r2.b, 255);
        gEllipse(x + 470, GROUND + 18, 60, 34, (uint8_t)r1.r, (uint8_t)r1.g, (uint8_t)r1.b, 255);
      } break;
      case L_LOGS: {
        C3 b = T3(0x7b5638), e = T3(0xc9a073), d = T3(0x5c3f28);
        gLine(x - 380, GROUND + 26, x + 20, GROUND + 14, 70, (uint8_t)b.r, (uint8_t)b.g, (uint8_t)b.b, 255);
        gLine(x - 360, GROUND + 6, x, GROUND - 6, 12, (uint8_t)d.r, (uint8_t)d.g, (uint8_t)d.b, 150);
        gEllipse(x + 20, GROUND + 14, 22, 35, (uint8_t)e.r, (uint8_t)e.g, (uint8_t)e.b, 255);
        gEllipse(x + 20, GROUND + 14, 10, 17, (uint8_t)d.r, (uint8_t)d.g, (uint8_t)d.b, 255);
        gLine(x + 300, GROUND + 30, x + 520, GROUND + 22, 44, (uint8_t)b.r, (uint8_t)b.g, (uint8_t)b.b, 255);
        gEllipse(x + 520, GROUND + 22, 14, 22, (uint8_t)e.r, (uint8_t)e.g, (uint8_t)e.b, 255);
      } break;
      default: break;
    }
  }
}

// little grass blades and flowers scattered on the ground (only when close enough to see them)
static void drawGroundDetail() {
  if (cam.z < 0.08f) return;
  const Mat cm = camMat(); gSetMatrix(cm);
  const float CELL = 90;
  int c0 = (int)((cam.x - 64 / cam.z) / CELL) - 1, c1 = (int)((cam.x + 64 / cam.z) / CELL) + 1;
  C3 lt = lightTint;
  C3 bl = { 0x86 * lt.r, 0xb0 * lt.g, 0x6c * lt.b };
  for (int c = c0; c <= c1; c++) {
    for (int r = 0; r < 6; r++) {
      uint32_t h = hash32(c * 131 + r * 7 + 99991);
      float x = c * CELL + (h & 255) / 255.0f * CELL, lane = (r + ((h >> 8) & 255) / 255.0f) / 6.0f * 1.35f - 0.05f;
      float y = laneY(lane), d = laneD(lane);
      float sw = sinf(T * 1.7f + x * 0.01f) * (2 + 10 * wind) * d;
      gLine(x, y, x - 6 * d + sw, y - 20 * d, 3.5f * d, (uint8_t)bl.r, (uint8_t)bl.g, (uint8_t)bl.b, 200);
      gLine(x + 6 * d, y, x + 10 * d + sw, y - 16 * d, 3.5f * d, (uint8_t)bl.r, (uint8_t)bl.g, (uint8_t)bl.b, 200);
      int s = nearestSite(x);
      bool flowers = (SITES[s].land == L_FLOWERS && fabsf(SITES[s].x - x) < 1000) || ((h >> 20) & 15) == 0;
      if (flowers && ((h >> 16) & 3) != 0) {
        static const uint32_t FC[] = { 0xf6a6c1, 0xfff1a8, 0xffffff, 0xc7a6f6 };
        C3 f = hexc(FC[(h >> 24) & 3]); f = { f.r * lt.r, f.g * lt.g, f.b * lt.b };
        gEllipse(x + 20 * d, y - 12 * d + sw * 0.5f, 7 * d, 6 * d, (uint8_t)f.r, (uint8_t)f.g, (uint8_t)f.b, 255);
        gEllipse(x + 20 * d, y - 12 * d + sw * 0.5f, 2.5f * d, 2.5f * d, 240, 190, 60, 255);
      }
    }
  }
}

// ============================================================ drawing: creatures
static void setTint() {
  gTint[0] = (int)(256 * lightTint.r); gTint[1] = (int)(256 * lightTint.g); gTint[2] = (int)(256 * lightTint.b);
}

static void drawAnimal(Animal& a) {
  const Rig& rig = *a.rig;
  const Mat cm = camMat();
  // shadow
  float sh = fmaxf(0.25f, 1 - a.alt / 500);
  gSetMatrix(cm);
  gEllipse(a.x, aGy(a) + 4, (rig.right - rig.left) * aSc(a) * 0.42f * sh, 14 * aDepth(a) * sh, 40, 60, 50, (uint8_t)(46 * sh));
  for (int i = 0; i < rig.nparts; i++) {
    const RigPart& p = rig.parts[i];
    if (p.wing && rig.fold && a.wingOpen < 0.04f) continue;
    gSetMatrix(mMul(cm, a.M[i]));
    gShade = p.dark ? 0.8f : 1.0f;
    gAlpha = (p.wing && rig.fold) ? (int)(256 * clampf(a.wingOpen * 1.6f, 0, 1)) : 256;
    gImage(p.img, 0, 0);
  }
  gShade = 1; gAlpha = 256;
}

static void drawItem(Item& it) {
  float d = laneD(it.lane);
  SpriteId img = it.img;
  const bool walking = it.pause <= 0 && it.held < 0 && it.fly <= 0;
  if (it.kind == I_ANT) img = walking ? (fmodf(it.t * 6, 1) < 0.5f ? SPR_ANT_R1 : SPR_ANT_R2) : SPR_ANT_R2;
  else if (it.kind == I_LADYBUG) img = it.pause > 0.8f ? SPR_LB_FRONT : (walking && fmodf(it.t * 5, 1) < 0.5f ? SPR_LB_R2 : SPR_LB_R1);
  const Sprite& S = SPRITES[img];
  float x = it.x, y = laneY(it.lane) + SINK * d * 0.6f - it.alt, sc = SIZE[it.kind] * d;
  if (it.held >= 0) { x = it.hx; y = it.hy + S.oh * sc * 0.45f; sc *= 0.85f; }
  const Mat cm = camMat();
  gSetMatrix(cm);
  if (it.held < 0 && it.kind != I_GRASS && it.kind != I_BUSH) {
    float g = laneY(it.lane) + 3, shv = it.kind == I_BUTTERFLY ? 0.08f : 0.16f;
    gEllipse(x, g, S.ow * sc * 0.38f, 7 * d, 40, 60, 50, (uint8_t)(255 * shv * fmaxf(0.3f, 1 - it.alt / 600)));
  }
  Mat m = cm; mT(m, x, y);
  float flip = 1, sx = 1, sy = 1, rot = 0;
  if (it.kind == I_ANT || it.kind == I_LADYBUG) {
    flip = it.dir;
    if (walking) { float f = it.kind == I_ANT ? 22 : 14; mT(m, 0, -fabsf(sinf(it.t * f)) * 3); rot = 0.05f * sinf(it.t * f); }
    if (it.held >= 0) rot = 0.6f * sinf(it.t * 18);
    if (it.kind == I_LADYBUG && it.fly > 0) {           // little buzzing wings
      Mat w = m; gSetMatrix(w);
      float f = fabsf(sinf(it.t * 40)), hh = S.oh * sc * 0.8f;
      gEllipse(-12, -hh, 22, 9 + 6 * f, 233, 243, 255, 140); gEllipse(12, -hh, 22, 9 + 6 * f, 233, 243, 255, 140);
    }
  } else if (it.kind == I_BUTTERFLY) {
    float rate = it.land ? 3 : 16; sx = 0.3f + 0.7f * fabsf(cosf(it.t * rate)); flip = it.facing;
    mT(m, 0, -S.oh * sc * 0.5f); rot = 0.15f * sinf(it.ph * 2);
  } else if (it.kind == I_GRASS) {
    sy = 1 - 0.45f * it.bite; rot = 0.08f * it.shake * sinf(it.t * 30) + (0.02f + 0.07f * wind) * sinf(it.t * (1.3f + wind * 2) + it.x);
  } else if (it.kind == I_BUSH) {
    rot = 0.05f * it.shake * sinf(it.t * 26) + 0.025f * wind * sinf(it.t * 1.7f + it.x);
  } else if (it.kind == I_NUT) { rot = it.rot; sx = sy = it.eat >= 0 ? fmaxf(0.05f, 1 - it.eat) : 1; }
  mR(m, rot / D2R); mS(m, sc * flip * sx, sc * sy);
  gSetMatrix(m);
  float ay = it.kind == I_BUTTERFLY ? 0.5f : 1;
  gImage(img, -S.ow / 2.0f, -S.oh * ay);
}

// ============================================================ drawing: overlays (speech, thoughts, rain, flash)
static void drawWordAt(int w, float sx, float sy, float pop, float al) {
  const Sprite& S = SPRITES[SPR_WORD0 + w];
  int mip = cam.z > 0.2f ? 0 : 1;
  float s = S.m[mip].s * pop;
  Mat m; m.a = m.d = s; m.e = roundf(sx - S.ow * s / 2); m.f = roundf(sy - S.oh * s / 2);
  gSetMatrix(m); gForceMip = mip; gAlpha = (int)(256 * al);
  gImage((SpriteId)(SPR_WORD0 + w), 0, 0);
  gForceMip = -1; gAlpha = 256;
}
static void drawFx(float dt) {
  for (auto& f : fxs) if (f.used) {
    f.t += dt;
    if (f.type == FX_CRUMB) { f.vy += 400 * dt; f.x += f.vx * dt; f.y += f.vy * dt; }
    else if (f.type == FX_NOTE) { f.x += f.vx * dt; f.y += f.vy * dt; }
    else f.y -= 40 * dt;
    if (f.t > f.life) { f.used = false; continue; }
  }
  if (cam.z < 0.09f) return;
  const Mat cm = camMat();
  for (auto& f : fxs) if (f.used) {
    float u = f.t / f.life, al = 1 - smooth(clampf((u - 0.6f) / 0.4f, 0, 1));
    if (f.type == FX_TEXT) drawWordAt(f.word, camScreenX(f.x), camScreenY(f.y), fminf(1, u * 6), al);
    else if (f.type == FX_CRUMB) { gSetMatrix(cm); gEllipse(f.x, f.y, 4, 4, 176, 122, 67, 255); }
    else {
      Mat m = cm; mT(m, f.x, f.y); gSetMatrix(m);
      uint8_t A = (uint8_t)(255 * al);
      gEllipse(0, 0, 10, 7, 43, 42, 46, A); gLine(9, -2, 9, -30, 4, 43, 42, 46, A); gLine(9, -30, 19, -24, 4, 43, 42, 46, A);
    }
  }
}
static void drawThought(const Animal& a) {
  if (a.thLife <= 0) return;
  const float hsc = aHeight(a) * cam.z;
  if (hsc < 20 && !(dir.st == ST_ANIMAL && animals + dir.subj == &a)) return;
  float u = a.thT / a.thLife, pop = smooth(u * 5) * (1 - smooth((u - 0.85f) / 0.15f));
  if (pop <= 0.01f) return;
  float side = a.type == T_SMALL ? 1 : a.facing;
  float hx = camScreenX(a.headX), hy = camScreenY(a.headY);
  float bx = clampf(hx + side * 12, 14, 114), by = clampf(hy - 22, 13, 115);
  gSetMatrix(Mat());
  uint8_t A = (uint8_t)(235 * pop);
  float r = 12 * pop;
  // trailing puffs from the head up to the bubble
  gEllipse(lerpf(hx, bx, 0.35f), lerpf(hy, by, 0.35f), 1.8f * pop, 1.8f * pop, 255, 255, 255, A);
  gEllipse(lerpf(hx, bx, 0.62f), lerpf(hy, by, 0.62f), 2.8f * pop, 2.8f * pop, 255, 255, 255, A);
  gEllipse(bx, by, r + 1, r * 0.85f + 1, 60, 60, 70, (uint8_t)(90 * pop));
  gEllipse(bx - r * 0.45f, by - r * 0.35f, r * 0.6f, r * 0.5f, 255, 255, 255, A);
  gEllipse(bx + r * 0.5f, by - r * 0.3f, r * 0.6f, r * 0.5f, 255, 255, 255, A);
  gEllipse(bx, by, r, r * 0.85f, 255, 255, 255, A);
  if (pop < 0.6f) return;
  const Sprite& S = SPRITES[a.thIcon];
  if (a.thIcon >= SPR_ICON_SUN) {                 // emoji icons: drawn 1:1
    Mat m; m.e = roundf(bx - S.ow / 2.0f); m.f = roundf(by - S.oh / 2.0f);
    gSetMatrix(m); gForceMip = 0; gImage(a.thIcon, 0, 0); gForceMip = -1;
  } else {                                         // a picture of a creature or plant from the meadow
    float s = 15.0f / fmaxf(S.ow, S.oh);
    Mat m; m.e = bx; m.f = by; mS(m, s, s); gSetMatrix(m);
    gImage(a.thIcon, -S.ow / 2.0f, -S.oh / 2.0f);
  }
}
static float rainX[60], rainY[60];
static void drawRain(float dt) {
  if (rainAmt < 0.02f) return;
  gSetMatrix(Mat());
  int n = (int)(60 * rainAmt);
  float slant = 3 + wind * 7;
  for (int i = 0; i < n; i++) {
    rainY[i] += (160 + (i % 5) * 20) * dt; rainX[i] += slant * 12 * dt;
    if (rainY[i] > 132) { rainY[i] = -8; rainX[i] = rnd(-20, 128); }
    if (rainX[i] > 132) rainX[i] -= 150;
    gLine(rainX[i], rainY[i], rainX[i] + slant * 0.7f, rainY[i] + 7, 1, 210, 220, 240, (uint8_t)(110 * rainAmt));
  }
}
static void applyFlash() {
  if (flash <= 0.01f) return;
  int a = (int)(flash * flash * 150);
  for (int i = 0; i < 128 * 128; i++) {
    uint16_t c = FB[i];
    int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    r += ((31 - r) * a) >> 8; g += ((63 - g) * a) >> 8; b += ((31 - b) * a) >> 8;
    FB[i] = (uint16_t)((r << 11) | (g << 5) | b);
  }
}

// ============================================================ frame
struct DrawEnt { float z; int16_t idx; bool animal; };
static DrawEnt ents[MAX_ANIMALS + MAX_ITEMS];

void meadowSetFramebuffer(uint16_t* fb) { FB = fb; }

void meadowInit(uint16_t* fb, uint32_t seed) {
  superCloseLeft=0; closeRng=(seed^0xb5297a4du)?(seed^0xb5297a4du):1; superCloseIn=150+closeRandom()*150;
  rs = seed ? seed : 1; for (int i = 0; i < 8; i++) rnext();
  FB = fb;
  for (int k = 0; k < KIND_COUNT; k++) {
    for (int s = 0; s < NS; s++) partOf[k][s] = -1;
    for (int i = 0; i < 16; i++) slotOf[k][i] = -1;
    for (int i = 0; i < RIGS[k].nparts; i++)
      for (int s = 0; s < NS; s++) if (!strcmp(RIGS[k].parts[i].n, SLOTN[s])) { slotOf[k][i] = (int8_t)s; partOf[k][s] = (int8_t)i; }
  }
  buildWorld();
  for (int i = 0; i < 14; i++) { cloudU[i] = rnd(0, 9000); cloudAlt[i] = rnd(500, 1100); cloudS[i] = rnd(0.8f, 1.8f); }
  for (int i = 0; i < 60; i++) { rainX[i] = rnd(0, 128); rainY[i] = rnd(0, 128); }
  dir.auto_ = true;
  int s0 = irand(NSITES);
  cam.x = camTX = SITES[s0].x; cam.y = camTY = GROUND - 100; cam.z = camTZ = 0.15f;
  startStory(ST_SITE, s0);
  updateSky(0);
}

void meadowFrame(float dt, const MeadowInput& in) {
  dt = fminf(dt, 0.05f);
  for (float rem = dt * timeScale; rem > 1e-5f; ) {      // fast-forward runs several small steps
    float st = fminf(rem, 0.05f); rem -= st;
    DT = st; T += st;
    updateSky(st);
    updateItems(st);
    for (int i = 0; i < nAnimals; i++) updateAnimal(animals[i], st);
  }
  director(dt, in);

  gBegin(FB);
  gTint[0] = gTint[1] = gTint[2] = 256;
  drawBackdrop();
  drawClouds(dt * timeScale);
  drawLandmarks();
  drawGroundDetail();
  setTint();
  // creatures and plants by depth; flying things on top
  const float vx0 = cam.x - 64 / cam.z, vx1 = cam.x + 64 / cam.z;
  int n = 0;
  for (int i = 0; i < nAnimals; i++) {
    const Animal& a = animals[i]; float m = aHeight(a) * 1.2f;
    if (a.x + m < vx0 || a.x - m > vx1) continue;
    ents[n++] = { a.lane + (a.alt > 1 ? 10 : 0) + 0.001f, (int16_t)i, true };
  }
  for (int i = 0; i < MAX_ITEMS; i++) {
    const Item& it = items[i]; if (!it.used || it.dead || it.held >= 0) continue;
    float m = SPRITES[it.img].ow * SIZE[it.kind];
    if (it.x + m < vx0 || it.x - m > vx1) continue;
    ents[n++] = { it.lane + (it.kind == I_BUTTERFLY && !it.land ? 10.5f : 0) + (it.kind == I_GRASS ? 0.002f : 0), (int16_t)i, false };
  }
  for (int i = 1; i < n; i++) { DrawEnt e = ents[i]; int j = i - 1; while (j >= 0 && ents[j].z > e.z) { ents[j + 1] = ents[j]; j--; } ents[j + 1] = e; }
  for (int i = 0; i < n; i++) {
    if (ents[i].animal) {
      drawAnimal(animals[ents[i].idx]);
      for (auto& it : items) if (it.used && it.held == ents[i].idx) drawItem(it);
    } else drawItem(items[ents[i].idx]);
  }
  gTint[0] = gTint[1] = gTint[2] = 256;
  drawFx(dt * timeScale);
  for (int i = 0; i < n; i++) if (ents[i].animal) drawThought(animals[ents[i].idx]);
  drawRain(dt);
  applyFlash();
}

// ============================================================ console, debug
void meadowCommand(const char* c) {
  if (!strcmp(c, "next")) nextStory();
  else if (!strcmp(c, "auto")) dir.auto_ = !dir.auto_;
  else if (!strcmp(c, "world")) startStory(ST_WORLD);
  else if (!strcmp(c, "scan")) startStory(ST_SCAN);
  else if (!strcmp(c, "crowd")) startStory(ST_CROWD);
  else if (!strcmp(c, "gather")) startStory(ST_GATHER, nearestSite(cam.x));
  else if (!strcmp(c, "site")) startStory(ST_SITE, nearestSite(cam.x));
  else if (!strcmp(c, "bug")) startStory(ST_BUG);
  else if (!strcmp(c, "butterfly")) startStory(ST_BUTTERFLY);
  else if (!strcmp(c, "nut")) startStory(ST_NUT);
  else if (!strcmp(c, "bush")) startStory(ST_BUSH);
  else if (!strncmp(c, "animal", 6)) {
    int pick = -1;
    if (c[6] == ' ') for (int i = 0; i < nAnimals && pick < 0; i++) if (!strcmp(RIGS[animals[i].kind].name, c + 7)) pick = i;
    startStory(ST_ANIMAL, pick);
  }
  else if (!strncmp(c, "do ", 3)) {                // do <action> on the watched animal
    int ai = dir.st == ST_ANIMAL ? dir.subj : 0;
    for (int i = 1; i < A_COUNT; i++) if (!strcmp(DEFS[i].name, c + 3)) { animals[ai].act = A_NONE; startAction(animals[ai], i, true); }
  }
  else if (!strcmp(c, "think")) { int ai = dir.st == ST_ANIMAL ? dir.subj : 0; think(animals[ai], pickThought(animals[ai])); }
  else if (!strcmp(c, "clear")) { weather = W_CLEAR; weatherLeft = 120; }
  else if (!strcmp(c, "cloudy")) { weather = W_CLOUDY; weatherLeft = 120; }
  else if (!strcmp(c, "wind")) { weather = W_WINDY; weatherLeft = 120; }
  else if (!strcmp(c, "rain")) { weather = W_RAIN; weatherLeft = 120; }
  else if (!strcmp(c, "storm")) { weather = W_STORM; weatherLeft = 60; nextBolt = 1; }
  else if (!strcmp(c, "night")) dayT = 0.02f;
  else if (!strcmp(c, "dusk")) dayT = 0.74f;
  else if (!strcmp(c, "dawn")) dayT = 0.255f;
  else if (!strcmp(c, "day")) dayT = 0.42f;
  else if (!strncmp(c, "legs ", 5)) sscanf(c + 5, "%f %f %f %f %f", &RF0, &RF1, &RH0, &RH1, &RY);
  else if (!strncmp(c, "fast ", 5)) timeScale = clampf((float)atof(c + 5), 0.1f, 20);
}

const char* meadowDebugState() {
  static char buf[200];
  const char* subj = "";
  char sb[40] = "";
  if (dir.st == ST_ANIMAL && dir.subj >= 0) { const Animal& a = animals[dir.subj]; snprintf(sb, sizeof sb, "%s#%d %s", RIGS[a.kind].name, dir.subj, DEFS[a.act].name); subj = sb; }
  else if ((dir.st == ST_BUG || dir.st == ST_NUT || dir.st == ST_BUTTERFLY || dir.st == ST_BUSH) && dir.subj >= 0) { snprintf(sb, sizeof sb, "%s#%d%s", IKIND_NAME[items[dir.subj].kind], dir.subj, items[dir.subj].used && !items[dir.subj].dead ? "" : " (gone)"); subj = sb; }
  else if (dir.st == ST_SITE || dir.st == ST_SCAN || dir.st == ST_GATHER) { snprintf(sb, sizeof sb, "site %d (%s)", dir.site, LAND_NAME[SITES[dir.site].land]); subj = sb; }
  snprintf(buf, sizeof buf, "story=%s %s t=%.0f/%.0f cam=%.0f,%.0f z=%.3f day=%.2f %s portrait=%s", STORY_NAME[dir.st], subj, dir.t, dir.dur, cam.x, cam.y, cam.z, dayT, WEATHER_NAME[weather], superCloseLeft>0?"close":"normal");
  return buf;
}

void meadowLedColor(uint8_t* rgb) {
  C3 c = mixc(skyTop, skyHor, 0.5f);
  if (flash > 0.2f) c = { 255, 255, 255 };
  rgb[0] = (uint8_t)c.r; rgb[1] = (uint8_t)c.g; rgb[2] = (uint8_t)c.b;
}

void meadowAudioState(uint8_t* out) {
  int ai=dir.st==ST_ANIMAL?dir.subj:-1;
  if(ai<0) {
    float best=80/fmaxf(cam.z,.009f);
    for(int i=0;i<nAnimals;++i){float d=fabsf(animals[i].headX-cam.x);if(d<best){best=d;ai=i;}}
  }
  out[0]=1;out[1]=weather;out[2]=SITES[nearestSite(cam.x)].land;
  out[3]=ai>=0?animals[ai].kind:255;out[4]=ai>=0?animals[ai].act:255;
  out[5]=(uint8_t)(clampf(dayT,0,1)*255);out[6]=dir.st;out[7]=superCloseLeft>0?1:0;
}
