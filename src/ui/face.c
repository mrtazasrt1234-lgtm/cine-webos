/* The faces of the profiles (see face.h): 16 characters drawn live, circles, rounded boxes and soft boxes only: some
   40 shapes for a small face, 45 to 150 for a large one.
   Coordinates below are in the disc's radius (u right, v down, -1..1); every character stays inside its disc. */
#include "ui/face.h"
#include "ui/gfx.h"
#include <math.h>
#include <string.h>

/* twelve disc colours for a dark page, none neon: light ones and deep ones, so every character reads on some */
static const uint32_t PAL[FACE_PALETTES] = { /* (the first twelve keep their places: profiles already made point at them) */
  0xffF3E6D0, /* cream */ 0xffF6B89A, /* peach */ 0xffE7B3B0, /* rose */  0xffCDBDEB, /* lilac */
  0xff9CCFF2, /* sky */   0xff8FD9B6, /* mint */  0xffF5D77A, /* butter */ 0xff4B3A86, /* violet */
  0xff1E4D4F, /* teal */  0xff3E5A3A, /* moss */  0xff3C5A80, /* dusk */  0xff44475A, /* slate */
  0xffFF8A80, /* coral */ 0xffFFB74D, /* orange */ 0xffDCE775, /* lime */ 0xff4DD0E1, /* aqua */
  0xff7986CB, /* indigo */ 0xffF48FB1, /* pink */ 0xffA1887F, /* mocha */ 0xff2B2B3A, /* night */
};
const unsigned face_starters[FACE_STARTERS] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
void face_colors(int pal, uint32_t *g, uint32_t *f) { pal = ((pal % FACE_PALETTES) + FACE_PALETTES) % FACE_PALETTES; if (g) *g = PAL[pal]; if (f) *f = PAL[pal]; }
uint32_t face_glow(unsigned seed, int pal) { (void)seed; uint32_t g; face_colors(pal, &g, NULL); return g; }
int face_kind(unsigned seed) { return (int)(seed % FACE_KINDS); }
void face_cache_clear(void) {}
static double T; /* the faces' clock */
void face_tick(float dt) { T += dt > 0.1f ? 0.1f : dt; }

/* ---- drawing in disc units, as an illustrator paints: every form is laid down in its local colour with a gradient to a
   cooler, deeper tone (shadows shift in hue, they are not just darker), then soft patches of paint over it: a warm light
   from the upper left, a cool bounce at the lower right, a shade where parts meet (ear bases, under a muzzle, round an
   eye), markings with soft edges, blush. Forms that make one silhouette (a head, its cheek fluff, its tufts) are drawn
   as a group: all their edges first, a little larger and in a deep tone of their own colour, then all their fills, so
   the group has one continuous inked line and no seams inside. Shapes only (one shader, one batch): circles, rounded
   boxes and soft boxes. Three levels of detail by size (LV): a small face keeps its forms and drops its texture. ---- */
static float CX, CY, R, INK, KM = 1; static int LV, PASS = 2; /* LV 2: d >= 260, 1: 150..260, 0: smaller. PASS 0: a group's edges, else fills */
#define INKED for (PASS = 0; PASS < 2; PASS++)
#define PI 3.14159265f
#define DARK 0xff35232Eu
#define WHITE 0xffFFFFFFu
#define PINK 0xffF4A3B4u
#define SHADE 0xff3A2150u /* the colour of a shade: a deep violet, never black */
static float OPEN, LX, LY;
static float U(float u) { return CX + u * R; }
static float V(float v) { return CY + v * R; }
static uint32_t fade(uint32_t c, float k) { return col_alpha(c, k); }
static uint32_t mul(uint32_t c, float r, float g, float b) { return (c & 0xff000000u) | ((uint32_t)(((c >> 16) & 255) * r) << 16) | ((uint32_t)(((c >> 8) & 255) * g) << 8) | (uint32_t)((c & 255) * b); }
static uint32_t lit(uint32_t c, float k) { float r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255; /* towards a warm light: it keeps its hue (a brown turns golden, not milky) */
  return (c & 0xff000000u) | ((uint32_t)(r + (255 - r) * k) << 16) | ((uint32_t)(g + (255 - g) * k * 0.86f) << 8) | (uint32_t)(b + (255 - b) * k * 0.6f); }
static uint32_t shd(uint32_t c, float k) { return col_mix(c, mul(c, 0.58f, 0.40f, 0.62f), k); } /* towards its own cool shadow */
static uint32_t ink(uint32_t c) { return mul(c, 0.56f, 0.42f, 0.50f); }                         /* the edge: a deep tone of the colour */
/* the group's paint: a gradient down the whole group (v0..v1), so its pieces join without a seam */
static uint32_t GT, GB, GI; static float G0, G1;
#define FLAT 0.42f /* how much of the painted shading stays: a touch of Android's flat design (1 = fully painted) */
static uint32_t pop(uint32_t c) { float r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255, m = (r + g + b) / 3; r = m + (r - m) * 1.18f; g = m + (g - m) * 1.18f; b = m + (b - m) * 1.18f; /* a little more colour, a little more light */
  r = r * 1.06f + 6; g = g * 1.06f + 6; b = b * 1.06f + 6; return (c & 0xff000000u) | ((uint32_t)(r > 255 ? 255 : r < 0 ? 0 : r) << 16) | ((uint32_t)(g > 255 ? 255 : g < 0 ? 0 : g) << 8) | (uint32_t)(b > 255 ? 255 : b < 0 ? 0 : b); }
static void grad(float v0, float v1, uint32_t top, uint32_t bot) { G0 = v0; G1 = v1; GT = pop(top); GB = pop(col_mix(top, bot, FLAT)); GI = ink(col_mix(top, bot, 0.5f)); }
static void paint(float v0, float v1, uint32_t c) { grad(v0, v1, c, shd(c, 0.55f)); }
static uint32_t gcol(float v) { float t = (v - G0) / (G1 - G0); return col_mix(GT, GB, t < 0 ? 0 : t > 1 ? 1 : t); }
/* a piece of the group: a rounded box, half sizes rx ry, corner rad (< 0: as round as it goes) */
static void P(float u, float v, float rx, float ry, float rad) {
  if (rad < 0 || rad > fminf(rx, ry)) rad = fminf(rx, ry);
  if (PASS == 0) { gfx_rrect(U(u - rx - INK), V(v - ry - INK), 2 * (rx + INK) * R, 2 * (ry + INK) * R, (rad + INK) * R, GI); return; }
  gfx_rrect_v(U(u - rx), V(v - ry), 2 * rx * R, 2 * ry * R, rad * R, gcol(v - ry), gcol(v + ry)); }
/* a cone (ears, horns, tufts, beaks): circles from r0 to r1, spaced by their own size so its edge is smooth to the tip */
static void K(float u0, float v0, float u1, float v1, float r0, float r1) {
  float L = hypotf(u1 - u0, v1 - v0), k = KM * (LV == 2 ? 0.55f : LV == 1 ? 0.68f : 0.88f), t = 0; int n = 0; if (L < 0.001f) L = 0.001f;
  for (;;) { float r = r0 + (r1 - r0) * t, u = u0 + (u1 - u0) * t, v = v0 + (v1 - v0) * t;
    if (PASS == 0) gfx_circle(U(u), V(v), (r + INK) * R, GI); else gfx_circle(U(u), V(v), r * R, gcol(v));
    if (t >= 1 || ++n >= 12) break; t += k * fmaxf(r, 0.012f) / L; if (t > 1) t = 1; } }
/* flat paint over the forms (never in a group's edge pass) */
static void F(float u, float v, float rx, float ry, float rad, uint32_t c) { if (rad < 0 || rad > fminf(rx, ry)) rad = fminf(rx, ry); gfx_rrect(U(u - rx), V(v - ry), 2 * rx * R, 2 * ry * R, rad * R, c); }
static void G(float u, float v, float rx, float ry, float rad, uint32_t t, uint32_t b) { if (rad < 0 || rad > fminf(rx, ry)) rad = fminf(rx, ry); gfx_rrect_v(U(u - rx), V(v - ry), 2 * rx * R, 2 * ry * R, rad * R, t, b); }
/* a soft patch reaching rx ry at most: f 1 = all soft (a breath of colour), small f = a painted edge */
static void S(float u, float v, float rx, float ry, float f, uint32_t c) { float b = f * fminf(rx, ry) * 0.5f, w = (rx - b) * 2 * R, h = (ry - b) * 2 * R; gfx_shadow(U(u) - w / 2, V(v) - h / 2, w, h, fminf(w, h) / 2, b * R, c); }
static void arc(float u, float v, float rad, float a0, float a1, float th, uint32_t c) { /* a line along an arc: dots close enough to read as a stroke */
  int n = (int)ceilf(fabsf(a1 - a0) * rad / (th * (LV == 2 ? 1.0f : LV == 1 ? 1.4f : 2.0f))); if (n < 2) n = 2; if (n > 14) n = 14;
  for (int i = 0; i <= n; i++) { float a = a0 + (a1 - a0) * i / (float)n; gfx_circle(U(u + cosf(a) * rad), V(v + sinf(a) * rad), th * R, c); } }
static float TH(float th) { return fmaxf(th, 1.1f / R); } /* a line never thinner than it can be seen */
/* a form's lit side, laid over its shaded base a little up and to the left: the base stays as a soft shadow along the
   lower right and a deeper rim all round, as paint goes on in two tones (h, k: half sizes; rad as P) */
static void lift(float u, float v, float rx, float ry, float rad, uint32_t c) { const float d = 0.05f, b = 0.032f; if (rad < 0 || rad > fminf(rx, ry)) rad = fminf(rx, ry);
  float w = (rx - d) * 2 * R, h = (ry - d) * 2 * R; gfx_shadow(U(u - 0.014f) - w / 2, V(v - 0.024f) - h / 2, w, h, fmaxf(rad - d, 0.01f) * R, b * R, c); }
/* the light on a head (its box: centre, half sizes): warm, from the upper left */
static void light(float u, float v, float hw, float hh, uint32_t c) { S(u - 0.22f * hw, v - 0.42f * hh, 0.60f * hw, 0.42f * hh, 1, fade(lit(c, 0.5f), 0.6f * FLAT)); }
/* a muzzle: two pads and a chin, w half across */
static void muzzle(float v, float w, uint32_t c) { uint32_t lo = shd(c, 0.28f);
  if (!LV) { G(0, v + 0.12f * w, w, 0.74f * w, -1, c, lo); return; }
  G(0, v + 0.34f * w, 0.66f * w, 0.5f * w, -1, c, lo); G(-0.44f * w, v, 0.56f * w, 0.56f * w, -1, c, col_mix(c, lo, 0.6f)); G(0.44f * w, v, 0.56f * w, 0.56f * w, -1, c, col_mix(c, lo, 0.6f)); }
static void ao(float u, float v, float rx, float ry, float a) { S(u, v, rx, ry, 1, fade(SHADE, a * FLAT)); } /* a shade where parts meet */
/* an eye: small, dark and glossy, a little deeper at the bottom, a crisp catchlight and a tiny second one, a hint of the
   lid's shadow over it; a blink squashes it shut to a clean curved line (lid: that line's colour). white > 0: on a white
   of the eye that big, the eye looking about inside it */
static void eye(float x, float y, float r, float white, uint32_t lid) {
  float o = OPEN, wr = white > 0 ? white : r;
  if (o < 0.3f) { arc(x, y - wr * 0.5f, wr * 0.9f, 0.2f * PI, 0.8f * PI, TH(fmaxf(0.02f, wr * 0.13f)), lid); return; }
  if (white > 0) { F(x, y, wr + INK, wr * o + INK, -1, fade(DARK, 0.8f)); G(x, y, wr, wr * o, -1, 0xffECE5F4u, WHITE); x += LX * (wr - r) * 0.55f; y += LY * (wr - r) * 0.4f * o; }
  else if (LV) ao(x, y - r * 0.45f, r * 1.35f, r * o * 1.2f, 0.16f);
  float h = r * o; G(x, y, r, h, -1, col_mix(DARK, WHITE, 0.16f), col_mix(DARK, 0xff000000u, 0.35f));
  if (o > 0.55f) { F(x - r * 0.3f, y - h * 0.36f, r * 0.34f, r * 0.34f, -1, WHITE); F(x + r * 0.34f, y + h * 0.36f, r * 0.13f, r * 0.13f, -1, fade(WHITE, 0.85f)); } }
static void eyes(float v, float sp, float r, float white, uint32_t lid) { for (int s = -1; s <= 1; s += 2) eye(s * sp + (white > 0 ? 0 : LX * r * 0.45f), v + (white > 0 ? 0 : LY * r * 0.35f), r, white, lid); }
static void blush(float v, float sp, float r, uint32_t c) { for (int s = -1; s <= 1; s += 2) S(s * sp, v, r * 1.25f, r * 0.85f, 1, fade(c, 0.62f)); }
static void nose(float u, float v, float rx, float ry, uint32_t c) { G(u, v, rx, ry, -1, lit(c, 0.12f), shd(c, 0.5f)); if (LV) F(u - rx * 0.3f, v - ry * 0.38f, rx * 0.34f, ry * 0.26f, -1, fade(WHITE, 0.55f)); }
static void smile(float u, float v, float w, float th, uint32_t c) { arc(u, v - w, w, 0.2f * PI, 0.8f * PI, TH(th), c); }
static void mouthw(float v, float w, float th, uint32_t c) { arc(-w, v, w, 0.0f, 0.9f * PI, TH(th), c); arc(w, v, w, 0.1f * PI, PI, TH(th), c); } /* the little "w" under a nose */
static void whiskers(float v, float x0, float len, uint32_t c) { float th = TH(0.011f); for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 2; k++) F(s * (x0 + len / 2 - k * 0.02f), v + k * 0.075f, len / 2 - k * 0.02f, th, -1, c); }
static void fluff(float x, float y) { if (!LV) return; for (int s = -1; s <= 1; s += 2) { P(s * (x + 0.015f), y + 0.03f, 0.075f, 0.075f, -1); P(s * (x - 0.035f), y + 0.14f, 0.07f, 0.07f, -1); } } /* fluffy cheeks: scallops in the head's group */
static void stripe(float u, float v, float rx, float ry, uint32_t c) { S(u, v, rx, ry, 0.7f, c); } /* a marking in the fur: a soft dab */

static void character(int kind, float ph) {
  float tw = fmodf((float)T * 0.7f + ph, 5.0f), twitch = tw < 0.3f ? sinf(tw / 0.3f * PI) * 0.05f : 0; /* (now and then an ear moves) */
  float pulse = 0.5f + 0.5f * sinf((float)T * 3 + ph);
  switch (kind) {
    case 0: { const uint32_t o = 0xffF4A259, cr = 0xffFFF3E0, st = fade(0xffB85C28u, 0.8f), mo = 0xff7A3A2A; /* cat: a ginger tabby, green eyes */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.8f, -0.2f, shd(o, 0.12f)); K(s * 0.39f, -0.33f, s * 0.50f, -0.73f + (s < 0 ? twitch : 0), 0.19f, 0.045f); } }
      KM = 1.2f; for (int s = -1; s <= 1; s += 2) { float t = s < 0 ? twitch : 0; if (!LV) { F(s * 0.42f, -0.42f + t * 0.5f, 0.09f, 0.09f, -1, 0xffEFA9A6u); continue; } grad(-0.66f, -0.25f, 0xffF9C4BCu, 0xffD98A8Cu); K(s * 0.395f, -0.32f, s * 0.475f, -0.63f + t, 0.115f, 0.02f); ao(s * 0.36f, -0.3f, 0.2f, 0.12f, 0.4f); } KM = 1;
      INKED { paint(-0.36f, 0.62f, o); P(0, 0.12f, 0.56f, 0.48f, 0.45f); P(0, 0.27f, 0.6f, 0.25f, -1); fluff(0.56f, 0.3f); }
      lift(0, 0.12f, 0.56f, 0.48f, 0.45f, o); if (LV) lift(0, 0.27f, 0.6f, 0.25f, -1, o); light(0, 0.12f, 0.56f, 0.48f, o);
      stripe(0, -0.25f, 0.03f, 0.1f, st); stripe(-0.13f, -0.26f, 0.026f, 0.07f, st); stripe(0.13f, -0.26f, 0.026f, 0.07f, st);
      if (LV) for (int s = -1; s <= 1; s += 2) { stripe(s * 0.51f, 0.1f, 0.06f, 0.022f, st); stripe(s * 0.535f, 0.19f, 0.055f, 0.02f, st); }
      muzzle(0.31f, 0.17f, cr);
      eyes(0.07f, 0.25f, 0.085f, 0, DARK); blush(0.31f, 0.4f, 0.075f, 0xffF27F8Eu);
      mouthw(0.315f, 0.05f, 0.014f, mo); nose(0, 0.26f, 0.05f, 0.034f, 0xffF08FA0u);
      if (LV) whiskers(0.31f, 0.4f, 0.22f, fade(mo, 0.45f)); break; }
    case 1: { const uint32_t t = 0xffE6B47C, ear = 0xff915838, cr = 0xffFFF3DF, nz = 0xff3A2A30; /* dog: tan, a brown patch over one eye */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.2f, 0.46f, ear); P(s * 0.53f, 0.13f + (s < 0 ? twitch : 0), 0.16f, 0.31f, -1); } }
      for (int s = -1; s <= 1; s += 2) lift(s * 0.53f, 0.13f + (s < 0 ? twitch : 0), 0.16f, 0.31f, -1, ear);
      INKED { paint(-0.44f, 0.62f, t); P(0, 0.07f, 0.53f, 0.49f, 0.46f); P(0, 0.33f, 0.38f, 0.28f, -1); }
      lift(0, 0.07f, 0.53f, 0.49f, 0.46f, t); if (LV) lift(0, 0.33f, 0.38f, 0.28f, -1, t); light(0, 0.07f, 0.53f, 0.49f, t);
      S(-0.235f, -0.05f, 0.2f, 0.21f, 0.3f, fade(ear, 0.95f)); muzzle(0.27f, 0.25f, cr);
      if (LV) for (int s = -1; s <= 1; s += 2) F(s * 0.22f, -0.235f, 0.055f, 0.03f, -1, fade(s < 0 ? lit(ear, 0.45f) : cr, 0.9f));
      eyes(-0.04f, 0.225f, 0.08f, 0, DARK);
      INKED { paint(0.38f, 0.52f, 0xffF0788Cu); P(0, 0.44f + 0.015f * pulse, 0.058f, 0.065f, -1); }
      if (LV) F(0, 0.45f + 0.015f * pulse, TH(0.007f), 0.03f, -1, fade(0xffB8405Au, 0.7f));
      F(0, 0.31f, TH(0.012f), 0.04f, -1, nz); mouthw(0.355f, 0.065f, 0.014f, nz); nose(0, 0.215f, 0.10f, 0.068f, nz);
      blush(0.19f, 0.41f, 0.065f, 0xffF27F8Eu); break; }
    case 2: { const uint32_t b = 0xffA87244, l = 0xffEFCFA6, nz = 0xff3A2428; /* bear */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.56f, -0.18f, b); P(s * 0.43f, -0.35f + (s < 0 ? twitch * 0.5f : 0), 0.18f, 0.18f, -1); } }
      for (int s = -1; s <= 1; s += 2) { G(s * 0.43f, -0.34f + (s < 0 ? twitch * 0.5f : 0), 0.10f, 0.10f, -1, shd(l, 0.45f), l); if (LV) ao(s * 0.38f, -0.25f, 0.17f, 0.1f, 0.38f); }
      INKED { paint(-0.4f, 0.64f, b); P(0, 0.12f, 0.56f, 0.5f, 0.48f); P(0, 0.27f, 0.595f, 0.25f, -1); fluff(0.555f, 0.3f); if (LV) { K(-0.03f, -0.36f, -0.07f, -0.44f, 0.05f, 0.02f); K(0.04f, -0.36f, 0.06f, -0.45f, 0.05f, 0.02f); } }
      lift(0, 0.12f, 0.56f, 0.5f, 0.48f, b); if (LV) lift(0, 0.27f, 0.595f, 0.25f, -1, b); light(0, 0.12f, 0.56f, 0.5f, b);
      muzzle(0.3f, 0.21f, l);
      eyes(0.03f, 0.23f, 0.08f, 0, DARK);
      F(0, 0.31f, TH(0.012f), 0.035f, -1, nz); mouthw(0.345f, 0.052f, 0.014f, nz); nose(0, 0.24f, 0.088f, 0.06f, nz);
      blush(0.27f, 0.42f, 0.07f, 0xffF0808Au); break; }
    case 3: { const uint32_t w = 0xffFAF4EE, mo = 0xff8A5A6A; /* bunny */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.86f, 0.0f, w); P(s * 0.2f, -0.5f + (s > 0 ? -twitch : 0), 0.12f, 0.33f, -1); } }
      for (int s = -1; s <= 1; s += 2) { float t = s > 0 ? -twitch : 0; lift(s * 0.2f, -0.5f + t, 0.12f, 0.33f, -1, w); G(s * 0.2f, -0.47f + t, 0.06f, 0.25f, -1, 0xffF9BDC8u, 0xffE88FA3u); if (LV) ao(s * 0.2f, -0.2f, 0.15f, 0.1f, 0.3f); }
      INKED { paint(-0.2f, 0.66f, w); P(0, 0.24f, 0.5f, 0.42f, 0.41f); P(0, 0.36f, 0.545f, 0.22f, -1); fluff(0.505f, 0.38f); if (LV) { K(-0.02f, -0.15f, -0.06f, -0.24f, 0.05f, 0.02f); K(0.04f, -0.15f, 0.07f, -0.23f, 0.045f, 0.02f); } }
      lift(0, 0.24f, 0.5f, 0.42f, 0.41f, w); if (LV) lift(0, 0.36f, 0.545f, 0.22f, -1, w);
      eyes(0.19f, 0.215f, 0.08f, 0, DARK);
      INKED { grad(0.38f, 0.5f, WHITE, 0xffE2DAECu); P(0, 0.44f, 0.045f, 0.05f, 0.02f); } if (LV) F(0, 0.445f, TH(0.006f), 0.04f, -1, fade(mo, 0.5f));
      mouthw(0.37f, 0.048f, 0.014f, mo); nose(0, 0.315f, 0.046f, 0.032f, 0xffF08FA0u);
      blush(0.35f, 0.36f, 0.075f, 0xffF58FA4u); break; }
    case 4: { const uint32_t o = 0xffF07C36, w = 0xffFFF6EA, dk = 0xff4A2A2E; /* fox */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.8f, -0.2f, shd(o, 0.1f)); K(s * 0.39f, -0.31f, s * 0.52f, -0.74f + (s < 0 ? twitch : 0), 0.195f, 0.045f); } }
      KM = LV ? 1.2f : 1.5f; for (int s = -1; s <= 1; s += 2) { float t = s < 0 ? twitch : 0; grad(-0.8f, -0.5f, dk, 0xff6A3A34u); K(s * 0.455f, -0.52f + t * 0.6f, s * 0.52f, -0.74f + t, 0.105f, 0.04f);
        if (!LV) { F(s * 0.41f, -0.38f + t * 0.4f, 0.085f, 0.085f, -1, 0xffF6DCCCu); continue; } grad(-0.5f, -0.25f, w, 0xffEFC9B4u); K(s * 0.39f, -0.3f, s * 0.435f, -0.47f + t * 0.5f, 0.11f, 0.05f); ao(s * 0.36f, -0.28f, 0.2f, 0.12f, 0.4f); } KM = 1;
      INKED { paint(-0.38f, 0.62f, o); P(0, 0.1f, 0.56f, 0.46f, 0.42f); P(0, 0.36f, 0.3f, 0.26f, -1);
        KM = LV ? 1.2f : 1.45f; for (int s = -1; s <= 1; s += 2) K(s * 0.5f, 0.31f, s * 0.74f, 0.41f, 0.155f, 0.05f); KM = 1; }
      lift(0, 0.1f, 0.56f, 0.46f, 0.42f, o); light(0, 0.1f, 0.56f, 0.46f, o);
      for (int s = -1; s <= 1; s += 2) { KM = LV ? 1.2f : 1.5f; grad(0.2f, 0.5f, w, 0xffE6CFD6u); K(s * 0.42f, 0.355f, s * 0.7f, 0.405f, 0.115f, 0.035f); KM = 1; G(s * 0.19f, 0.39f, 0.18f, 0.16f, -1, w, 0xffEEDCDCu); }
      G(0, 0.47f, 0.2f, 0.12f, -1, w, 0xffE6CFD6u); if (LV) S(0, -0.14f, 0.07f, 0.13f, 0.6f, fade(lit(o, 0.5f), 0.6f));
      eyes(0.03f, 0.25f, 0.08f, 0, DARK);
      mouthw(0.395f, 0.045f, 0.013f, dk); nose(0, 0.325f, 0.066f, 0.048f, dk);
      blush(0.3f, 0.36f, 0.06f, 0xffF58FA0u); break; }
    case 5: { const uint32_t w = 0xffFCFBF7, k = 0xff2B2530; /* panda */
      INKED { for (int s = -1; s <= 1; s += 2) { grad(-0.56f, -0.18f, 0xff4C4458u, k); P(s * 0.43f, -0.35f + (s < 0 ? twitch * 0.5f : 0), 0.185f, 0.185f, -1); } }
      if (LV) for (int s = -1; s <= 1; s += 2) S(s * 0.43f - 0.05f, -0.42f, 0.09f, 0.07f, 1, fade(0xff9088A8u, 0.5f));
      INKED { paint(-0.4f, 0.64f, w); P(0, 0.12f, 0.57f, 0.5f, 0.48f); P(0, 0.27f, 0.6f, 0.25f, -1); fluff(0.56f, 0.3f); }
      lift(0, 0.12f, 0.57f, 0.5f, 0.48f, w); if (LV) lift(0, 0.27f, 0.6f, 0.25f, -1, w);
      for (int s = -1; s <= 1; s += 2) { G(s * 0.23f, 0.03f, 0.15f, 0.15f, -1, 0xff453D50u, k); F(s * 0.29f, 0.125f, 0.115f, 0.115f, -1, k); }
      eyes(0.05f, 0.235f, 0.052f, 0.078f, 0xffE6DEF0u);
      F(0, 0.31f, TH(0.012f), 0.03f, -1, k); mouthw(0.34f, 0.05f, 0.014f, k); nose(0, 0.255f, 0.075f, 0.05f, k);
      blush(0.33f, 0.4f, 0.07f, 0xffF58FA0u); break; }
    case 6: { const uint32_t g = 0xff7ECD5E, d = 0xff2F5E2E; /* frog */
      INKED { paint(-0.44f, 0.62f, g); P(0, 0.2f, 0.62f, 0.42f, 0.40f); P(-0.28f, -0.2f, 0.235f, 0.235f, -1); P(0.28f, -0.2f, 0.235f, 0.235f, -1); }
      lift(0, 0.2f, 0.62f, 0.42f, 0.40f, g); lift(-0.28f, -0.2f, 0.235f, 0.235f, -1, g); lift(0.28f, -0.2f, 0.235f, 0.235f, -1, g); light(0, 0.2f, 0.6f, 0.4f, g);
      if (LV) { F(-0.03f, 0.0f, 0.045f, 0.03f, -1, fade(shd(g, 0.7f), 0.55f)); F(0.09f, 0.045f, 0.028f, 0.02f, -1, fade(shd(g, 0.7f), 0.55f)); F(-0.13f, 0.055f, 0.026f, 0.018f, -1, fade(shd(g, 0.7f), 0.55f)); }
      for (int s = -1; s <= 1; s += 2) eye(s * 0.28f, -0.2f, 0.085f, 0.165f, DARK);
      F(0, 0.3f, 0.3f, TH(0.016f), -1, d); arc(-0.3f, 0.24f, 0.06f, 0.5f * PI, 1.05f * PI, TH(0.016f), d); arc(0.3f, 0.24f, 0.06f, -0.05f * PI, 0.5f * PI, TH(0.016f), d);
      F(-0.05f, 0.14f, 0.014f, 0.01f, -1, fade(d, 0.7f)); F(0.05f, 0.14f, 0.014f, 0.01f, -1, fade(d, 0.7f));
      blush(0.2f, 0.45f, 0.07f, 0xffF58A90u); break; }
    case 7: { const uint32_t b = 0xff966A4A, l = 0xffF0DAB6, bk = 0xffF5A93A; /* owl */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.75f, -0.3f, b); K(s * 0.32f, -0.4f, s * 0.5f, -0.72f + (s < 0 ? twitch : 0), 0.125f, 0.03f); } }
      INKED { paint(-0.42f, 0.64f, b); P(0, 0.12f, 0.57f, 0.52f, 0.5f); }
      lift(0, 0.12f, 0.57f, 0.52f, 0.5f, b); light(0, 0.12f, 0.57f, 0.52f, b);
      G(0, 0.45f, 0.24f, 0.16f, -1, l, shd(l, 0.3f));
      if (LV) { F(-0.09f, 0.43f, 0.035f, 0.013f, -1, fade(b, 0.6f)); F(0.09f, 0.43f, 0.035f, 0.013f, -1, fade(b, 0.6f)); F(0, 0.5f, 0.035f, 0.013f, -1, fade(b, 0.6f)); }
      for (int s = -1; s <= 1; s += 2) { if (LV) F(s * 0.225f, 0.02f, 0.255f, 0.255f, -1, shd(l, 0.4f)); G(s * 0.225f, 0.02f, 0.235f, 0.235f, -1, l, shd(l, 0.2f)); }
      for (int s = -1; s <= 1; s += 2) { if (OPEN >= 0.3f) G(s * 0.225f, 0.02f, 0.18f, 0.18f * OPEN, -1, 0xffF9C440u, 0xffE89A2Au); eye(s * 0.225f, 0.02f, 0.09f, 0.14f, DARK); };
      KM = LV ? 1 : 1.4f; INKED { paint(0.08f, 0.34f, bk); K(0, 0.17f, 0, 0.3f, 0.07f, 0.02f); } KM = 1; if (LV) F(-0.02f, 0.15f, 0.025f, 0.02f, -1, fade(WHITE, 0.6f));
      if (LV) { F(0, -0.27f, 0.02f, 0.02f, -1, fade(l, 0.85f)); F(-0.1f, -0.32f, 0.017f, 0.017f, -1, fade(l, 0.85f)); F(0.1f, -0.32f, 0.017f, 0.017f, -1, fade(l, 0.85f)); }
      break; }
    case 8: { const uint32_t n = 0xff3A4C7C, w = 0xffFCFBF7, bk = 0xffF7A83A; /* penguin */
      INKED { grad(-0.5f, 0.64f, n, 0xff1C2440u); P(0, 0.12f, 0.57f, 0.52f, 0.5f); K(0, -0.36f, 0.08f + twitch, -0.57f, 0.07f, 0.02f); if (LV) K(-0.04f, -0.36f, -0.1f, -0.5f, 0.05f, 0.02f); }
      lift(0, 0.12f, 0.57f, 0.52f, 0.5f, n); S(-0.14f, -0.22f, 0.26f, 0.12f, 1, fade(0xff8AA6E0u, 0.5f));
      F(-0.17f, 0.16f, 0.3f, 0.3f, -1, w); F(0.17f, 0.16f, 0.3f, 0.3f, -1, w); G(0, 0.36f, 0.3f, 0.21f, -1, w, 0xffD6CEECu);
      eyes(0.1f, 0.2f, 0.08f, 0, DARK);
      INKED { paint(0.2f, 0.36f, bk); P(0, 0.275f, 0.105f, 0.058f, -1); } F(0, 0.29f, 0.07f, TH(0.008f), -1, fade(ink(bk), 0.8f)); if (LV) F(-0.03f, 0.245f, 0.04f, 0.014f, -1, fade(WHITE, 0.6f));
      blush(0.31f, 0.33f, 0.07f, 0xffF58FA0u); break; }
    case 9: { const uint32_t g = 0xffBFB8D2, in = 0xffF7B6C6, mo = 0xff6A4A6A; /* mouse */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.56f, 0.0f, g); P(s * 0.44f, -0.26f + (s < 0 ? twitch : 0), 0.28f, 0.28f, -1); } }
      for (int s = -1; s <= 1; s += 2) { float t = s < 0 ? twitch : 0; lift(s * 0.44f, -0.26f + t, 0.28f, 0.28f, -1, g); G(s * 0.44f, -0.26f + t, 0.195f, 0.195f, -1, shd(in, 0.4f), in); if (LV) { F(s * 0.44f - 0.06f, -0.33f + t, 0.07f, 0.05f, -1, fade(lit(in, 0.7f), 0.6f)); ao(s * 0.33f, -0.08f, 0.2f, 0.13f, 0.38f); } }
      INKED { paint(-0.27f, 0.64f, g); P(0, 0.18f, 0.48f, 0.44f, 0.42f); P(0, 0.33f, 0.52f, 0.22f, -1); fluff(0.48f, 0.35f); if (LV) { K(-0.01f, -0.22f, 0.05f, -0.35f, 0.06f, 0.015f); K(-0.04f, -0.22f, -0.08f, -0.31f, 0.045f, 0.015f); } }
      lift(0, 0.18f, 0.48f, 0.44f, 0.42f, g); if (LV) lift(0, 0.33f, 0.52f, 0.22f, -1, g); light(0, 0.18f, 0.48f, 0.44f, g);
      muzzle(0.34f, 0.17f, 0xffF6F1F8u);
      eyes(0.13f, 0.2f, 0.08f, 0, DARK);
      if (LV) INKED { grad(0.38f, 0.47f, WHITE, 0xffE2DAECu); P(0, 0.42f, 0.036f, 0.034f, 0.012f); }
      mouthw(0.365f, 0.042f, 0.013f, mo); nose(0, 0.31f, 0.05f, 0.036f, 0xffF08FA0u);
      if (LV) whiskers(0.34f, 0.3f, 0.26f, fade(mo, 0.45f));
      blush(0.31f, 0.33f, 0.07f, 0xffF58FA4u); break; }
    case 10: { const uint32_t p = 0xffF9B4C4, sn = 0xffEF90A8, mo = 0xff8A3A56; /* pig */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.6f, -0.2f, sn); K(s * 0.35f, -0.3f, s * 0.52f, -0.47f + (s < 0 ? twitch : 0), 0.16f, 0.075f); } }
      KM = 1.2f; for (int s = -1; s <= 1; s += 2) { if (!LV) { F(s * 0.41f, -0.37f, 0.075f, 0.075f, -1, shd(sn, 0.4f)); continue; } grad(-0.5f, -0.28f, shd(sn, 0.3f), shd(sn, 0.55f)); K(s * 0.37f, -0.3f, s * 0.49f, -0.44f + (s < 0 ? twitch : 0), 0.09f, 0.035f); if (LV) ao(s * 0.34f, -0.27f, 0.18f, 0.1f, 0.3f); } KM = 1;
      INKED { paint(-0.4f, 0.64f, p); P(0, 0.12f, 0.56f, 0.5f, 0.48f); P(0, 0.27f, 0.595f, 0.25f, -1); }
      lift(0, 0.12f, 0.56f, 0.5f, 0.48f, p); if (LV) lift(0, 0.27f, 0.595f, 0.25f, -1, p); light(0, 0.12f, 0.56f, 0.5f, p);
      eyes(-0.01f, 0.25f, 0.08f, 0, DARK);
      smile(0, 0.475f, 0.06f, 0.014f, mo);
      INKED { paint(0.1f, 0.42f, sn); P(0, 0.27f, 0.2f, 0.135f, -1); } if (LV) F(-0.06f, 0.2f, 0.08f, 0.028f, -1, fade(lit(sn, 0.8f), 0.6f));
      G(-0.07f, 0.275f, 0.03f, 0.05f, -1, mo, 0xffB85070u); G(0.07f, 0.275f, 0.03f, 0.05f, -1, mo, 0xffB85070u);
      blush(0.2f, 0.44f, 0.07f, 0xffF0708Au); break; }
    case 11: { const uint32_t g = 0xffA8ACBE, in = 0xffF2E9EE, mo = 0xff3A3442; /* koala */
      INKED { for (int s = -1; s <= 1; s += 2) { paint(-0.5f, 0.12f, g); P(s * 0.47f, -0.18f, 0.26f, 0.26f, -1); if (LV) { P(s * 0.66f, -0.3f, 0.09f, 0.09f, -1); P(s * 0.69f, -0.1f, 0.09f, 0.09f, -1); P(s * 0.52f, -0.42f, 0.09f, 0.09f, -1); } } }
      for (int s = -1; s <= 1; s += 2) { lift(s * 0.47f, -0.18f, 0.26f, 0.26f, -1, g); G(s * 0.48f, -0.17f, 0.17f, 0.17f, -1, in, 0xffE8C4D4u); if (LV) ao(s * 0.36f, -0.04f, 0.2f, 0.14f, 0.36f); }
      INKED { paint(-0.33f, 0.64f, g); P(0, 0.15f, 0.52f, 0.46f, 0.45f); P(0, 0.3f, 0.56f, 0.23f, -1); fluff(0.52f, 0.32f); }
      lift(0, 0.15f, 0.52f, 0.46f, 0.45f, g); if (LV) lift(0, 0.3f, 0.56f, 0.23f, -1, g); light(0, 0.15f, 0.52f, 0.46f, g);
      eyes(0.07f, 0.275f, 0.08f, 0, DARK);
      smile(0, 0.485f, 0.045f, 0.013f, mo);
      INKED { grad(0.08f, 0.4f, 0xff5C5268u, 0xff29232Eu); P(0, 0.245f, 0.105f, 0.155f, -1); } F(-0.035f, 0.15f, 0.04f, 0.03f, -1, fade(WHITE, 0.5f));
      blush(0.3f, 0.42f, 0.07f, 0xffF58FA4u); break; }
    case 12: { const uint32_t y = 0xffFFD652, o = 0xffF59A32; /* chick */
      INKED { grad(-0.5f, 0.66f, y, 0xffEFA238u); P(0, 0.14f, 0.56f, 0.52f, 0.5f);
        K(0, -0.34f, 0.02f + twitch, -0.62f, 0.075f, 0.025f); if (LV) { K(-0.04f, -0.34f, -0.14f, -0.54f, 0.06f, 0.02f); K(0.04f, -0.34f, 0.16f, -0.51f, 0.06f, 0.02f); } }
      lift(0, 0.14f, 0.56f, 0.52f, 0.5f, y); light(0, 0.14f, 0.56f, 0.52f, y);
      eyes(0.05f, 0.25f, 0.08f, 0, DARK);
      INKED { grad(0.22f, 0.32f, shd(o, 0.3f), shd(o, 0.6f)); P(0, 0.27f, 0.065f, 0.04f, -1); } INKED { paint(0.14f, 0.3f, o); P(0, 0.205f, 0.1f, 0.056f, -1); }
      if (LV) F(-0.03f, 0.18f, 0.04f, 0.014f, -1, fade(WHITE, 0.6f));
      blush(0.28f, 0.4f, 0.075f, 0xffFF8A70u); break; }
    case 13: { const uint32_t pu = 0xff9674E4, h = 0xffFAECCD; /* monster: one eye */
      KM = LV ? 1 : 1.3f; INKED { for (int s = -1; s <= 1; s += 2) { grad(-0.7f, -0.25f, h, shd(h, 0.6f)); K(s * 0.31f, -0.35f, s * 0.44f, -0.66f, 0.105f, 0.03f); } } KM = 1;
      INKED { paint(-0.42f, 0.64f, pu); P(0, 0.12f, 0.57f, 0.52f, 0.48f); for (int s = -1; s <= 1; s += 2) { P(s * 0.5f, 0.36f, 0.13f, 0.13f, -1); if (LV) P(s * 0.575f, 0.14f, 0.1f, 0.1f, -1); } }
      lift(0, 0.12f, 0.57f, 0.52f, 0.48f, pu); light(0, 0.12f, 0.57f, 0.52f, pu);
      if (LV) { F(-0.38f, -0.1f, 0.05f, 0.036f, -1, fade(shd(pu, 0.8f), 0.5f)); F(0.4f, -0.04f, 0.038f, 0.028f, -1, fade(shd(pu, 0.8f), 0.5f)); F(0.32f, -0.2f, 0.026f, 0.02f, -1, fade(shd(pu, 0.8f), 0.5f)); }
      eye(0, -0.04f, 0.115f, 0.23f, DARK);
      F(0, 0.39f, 0.25f, 0.085f, -1, 0xff3A1E40u); F(0.03f, 0.435f, 0.1f, 0.04f, -1, 0xffF07A90u);
      F(-0.1f, 0.34f, 0.04f, 0.035f, 0.016f, WHITE); F(0.1f, 0.34f, 0.04f, 0.035f, 0.016f, WHITE);
      blush(0.19f, 0.46f, 0.06f, 0xffF58FC0u); break; }
    case 14: { const uint32_t g = 0xff8AE4C4, d = 0xff1E2440, ball = 0xffF7D872; /* alien */
      float bob = 0.03f * sinf((float)T * 2.2f + ph);
      INKED { for (int s = -1; s <= 1; s += 2) { float top = -0.66f - s * bob; grad(-0.75f, -0.35f, shd(g, 0.2f), shd(g, 0.4f)); P(s * 0.22f, (top - 0.38f) / 2, 0.024f, (-0.38f - top) / 2, -1); paint(-0.8f, -0.6f, ball); P(s * 0.22f, top - 0.04f, 0.07f, 0.07f, -1); } }
      if (LV) for (int s = -1; s <= 1; s += 2) F(s * 0.22f - 0.02f, -0.725f - s * bob, 0.022f, 0.022f, -1, fade(WHITE, 0.7f));
      INKED { paint(-0.44f, 0.66f, g); P(0, 0.02f, 0.57f, 0.44f, 0.44f); P(0, 0.3f, 0.38f, 0.34f, -1); }
      lift(0, 0.02f, 0.57f, 0.44f, 0.44f, g); if (LV) lift(0, 0.3f, 0.38f, 0.34f, -1, g); light(0, 0.04f, 0.57f, 0.46f, g);
      if (LV) { F(-0.2f, -0.27f, 0.045f, 0.03f, -1, fade(lit(g, 0.7f), 0.7f)); F(0.26f, -0.22f, 0.03f, 0.02f, -1, fade(lit(g, 0.7f), 0.7f)); F(0.1f, -0.3f, 0.02f, 0.015f, -1, fade(lit(g, 0.7f), 0.7f)); }
      for (int s = -1; s <= 1; s += 2) { float x = s * 0.24f + LX * 0.03f, y = 0.04f + LY * 0.02f, o = OPEN;
        if (o < 0.3f) { arc(x, y - 0.07f, 0.14f, 0.18f * PI, 0.82f * PI, TH(0.02f), d); continue; }
        if (LV) ao(x, y - 0.06f, 0.19f, 0.22f * o, 0.16f);
        G(x, y, 0.15f, 0.19f * o, -1, col_mix(d, WHITE, 0.16f), col_mix(d, 0xff000000u, 0.35f));
        if (o > 0.55f) { F(x - 0.05f, y - 0.085f * o, 0.045f, 0.045f, -1, WHITE); if (LV) F(x + 0.055f, y + 0.08f * o, 0.02f, 0.02f, -1, fade(WHITE, 0.9f)); } }
      F(-0.025f, 0.31f, 0.01f, 0.014f, -1, fade(d, 0.6f)); F(0.025f, 0.31f, 0.01f, 0.014f, -1, fade(d, 0.6f)); smile(0, 0.45f, 0.05f, 0.013f, fade(d, 0.85f));
      blush(0.33f, 0.3f, 0.06f, 0xffF08AC0u); break; }
    default: { const uint32_t m = 0xffC6CEDA, d = 0xff2B3040, glow = 0xff7FE8F5; /* robot */
      uint32_t lamp = col_mix(0xffB03838u, 0xffFF7A6Au, pulse);
      G(0, -0.5f, 0.018f, 0.12f, -1, 0xff6A7488u, d);
      INKED { grad(-0.72f, -0.58f, lit(lamp, 0.25f), shd(lamp, 0.4f)); P(0, -0.65f, 0.065f, 0.065f, -1); } if (LV) F(-0.02f, -0.675f, 0.02f, 0.02f, -1, fade(WHITE, 0.7f));
      INKED { grad(-0.1f, 0.3f, 0xff7A859Cu, 0xff3A4254u); P(-0.56f, 0.1f, 0.07f, 0.15f, 0.04f); P(0.56f, 0.1f, 0.07f, 0.15f, 0.04f); }
      INKED { grad(-0.42f, 0.56f, lit(m, 0.1f), shd(m, 0.6f)); P(0, 0.07f, 0.52f, 0.47f, 0.17f); }
      lift(0, 0.07f, 0.52f, 0.47f, 0.17f, lit(m, 0.2f)); F(-0.1f, -0.325f, 0.3f, 0.022f, -1, fade(WHITE, 0.75f));
      F(0, -0.02f, 0.415f, 0.22f, 0.135f, shd(m, 0.7f)); G(0, -0.02f, 0.39f, 0.195f, 0.115f, 0xff3C4560u, 0xff1C2030u);
      if (LV) { F(-0.2f, -0.15f, 0.12f, 0.018f, -1, fade(WHITE, 0.22f)); F(-0.03f, -0.15f, 0.025f, 0.018f, -1, fade(WHITE, 0.22f)); }
      for (int s = -1; s <= 1; s += 2) { float x = s * 0.17f + LX * 0.04f, y = -0.03f + LY * 0.02f, ry = 0.085f * OPEN + 0.008f;
        G(x, y, 0.085f, ry, -1, lit(glow, 0.35f), glow); if (LV && OPEN > 0.55f) F(x - 0.028f, y - 0.03f, 0.024f, 0.024f, -1, fade(WHITE, 0.9f)); }
      arc(0, 0.065f, 0.05f, 0.2f * PI, 0.8f * PI, TH(0.012f), glow);
      F(-0.31f, 0.08f, 0.032f, 0.022f, -1, fade(PINK, 0.9f)); F(0.31f, 0.08f, 0.032f, 0.022f, -1, fade(PINK, 0.9f));
      for (int k = 0; k < 4; k++) G(-0.165f + k * 0.11f, 0.36f, 0.04f, 0.05f, 0.014f, d, 0xff566078u);
      if (LV) for (int s = -1; s <= 1; s += 2) { F(s * 0.42f, -0.3f, 0.024f, 0.024f, -1, shd(m, 0.6f)); F(s * 0.42f, 0.44f, 0.024f, 0.024f, -1, shd(m, 0.75f)); }
      break; }
  }
}
void face_draw(unsigned seed, int pal, float cx, float cy, float d, const FaceLife *life, float alpha) {
  if (alpha <= 0.002f || d <= 1) return;
  int kind = face_kind(seed); float ph = (float)(kind * 1.37 + fmod(cx * 0.013 + cy * 0.007, 6.28)); /* (each face its own moment) */
  float cyc = fmodf((float)T + ph * 1.3f, 4.3f), auto_blink = cyc < 0.16f ? 1 - fabsf(cyc - 0.08f) / 0.08f : 0; /* a blink every few seconds */
  float blink = life ? fmaxf(life->blink, auto_blink) : auto_blink, sq = life ? life->squint : 0;
  OPEN = (1 - blink) * (1 - 0.7f * sq); if (OPEN < 0.04f) OPEN = 0.04f;
  LX = life ? life->lookX : 0.45f * sinf((float)T * 0.55f + ph); LY = life ? life->lookY : 0.18f * sinf((float)T * 0.8f + ph * 2);
  LV = d >= 260 ? 2 : d >= 150 ? 1 : 0; R = d / 2; INK = fmaxf(1.0f / R, 0.016f); PASS = 2;
  CX = cx; CY = cy + 0.018f * R * sinf((float)T * 1.7f + ph); /* (breathing) */
  if (alpha < 1) gfx_opacity_push(alpha); int lv = gfx_live_shapes(1); /* (a face's sizes change as it moves: no corner pieces made for them) */
  uint32_t g; face_colors(pal, &g, NULL); g = pop(g); gfx_rrect_v(cx - R, cy - R, 2 * R, 2 * R, R, lit(g, 0.06f), shd(g, 0.12f)); /* (the disc: flat, a whisper of light from above) */
  gfx_ring(cx - R, cy - R, 2 * R, 2 * R, R, fmaxf(1.0f, 0.04f * R), col_alpha(shd(g, 1), 0.10f));
  { float by = CY; CY = cy; S(0, 0.02f, 0.78f, 0.74f, 1, fade(col_mix(g, 0xffffffffu, 0.45f), 0.28f)); CY = by; } /* (a soft glow behind the head: centred, in its own colour made lighter, never a haze to one side) */
  if (life && life->turn) CX += life->turn * 0.11f * R; /* (the head turns inside its disc; the disc stays) */
  S(0, 0.2f, 0.66f, 0.6f, 0.45f, fade(SHADE, 0.14f)); /* (the head's soft shadow on the disc, light) */
  character(kind, ph);
  gfx_live_shapes(lv); if (alpha < 1) gfx_opacity_pop();
}
