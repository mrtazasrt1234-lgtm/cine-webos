/* The crash-report card (core/crashrep.c says when): after a crash, the first time only, on Home once it has been still
   a moment, never over a film, the guide or any other card. The support card's look and keys: Home frosted behind,
   a glass sheet, what happened and what would be sent, the keys under the words: OK sends (now and from now on),
   Back not this time, Down reaches "Never ask again" (OK there ends the asking). */
#include "screens/crashcard.h"
#include "screens/welcome.h"
#include "screens/player.h"
#include "core/crashrep.h"
#include "core/app.h"
#include "core/keys.h"
#include "core/hit.h"
#include "core/i18n.h"
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/widgets.h"
#include "core/anim.h"
#include "ui/orbs.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CW 1320.0f
#define CH 560.0f
#define TW 1080.0f
#define HS 1.25f
#define ICON 56.0f
#define TPX 48
#define TLH 58.0f
#define MPX 30
#define MLH 46.0f
#define HGAP 30.0f
static struct { int open, closing, shown, never; double openAt, closeAt; Tween in, nvA; Nudge nudge; Orbs co; } C;
static SGlass glass; static Screen card;
static const char *title_t(void) { return T("Cine closed unexpectedly"); }
static const char *line_t(void) { return T("Send crash reports by themselves? Only what led to the crash, sealed so only the developer can read it, and deleted after 30 days."); }

static void open_card(void) {
  C.open = 1; C.closing = 0; C.shown = 1; C.never = 0; C.openAt = app_now(); tween_set(&C.in, 0); tween_to(&C.in, 1, 0.5f, EASE_OUT); tween_set(&C.nvA, 0); orbs_place(&C.co, 0, 1.8f);
  sglass_bake(&glass, 0, 0, SB_W, SB_H); app_overlay = &card; fprintf(stderr, "[crashrep] the card asks\n"); }
static void close_card(int choice) { if (!C.open || C.closing) return; C.closing = 1; C.closeAt = app_now(); tween_to(&C.in, 0, 0.32f, EASE_CSS_EASE); orbs_push(&C.co, ORB_BACK, 0.6f); crashrep_answer(choice); }
static void finish(void) { C.open = C.closing = 0; if (app_overlay == &card) app_overlay = NULL; sglass_free(&glass); }
int  crashcard_open(void) { return C.open; }
int  crashcard_covers(void) { return C.open && !C.closing && C.in.v >= 0.999f && glass.ok && glass.a.v >= 0.999f; }
void crashcard_tick(void) {
  if (C.open || C.shown) return;
  int force = getenv("SB_CRASHCARD") != NULL; /* (development: the card on Home whatever is waiting; its answer changes nothing) */
  if (!force && !crashrep_asking()) return;
  if (!app_splash_done || SCR != SCR_HOME || app_overlay || welcome_is_open() || player_open() || app_idle() < 1.5f) return;
  open_card(); }

static void hit_send(int i, int b) { (void)i; (void)b; close_card(getenv("SB_CRASHCARD") ? 0 : 1); }
static void hit_later(int i, int b) { (void)i; (void)b; close_card(0); }
static void hit_never(int i, int b) { (void)i; (void)b; close_card(getenv("SB_CRASHCARD") ? 0 : -1); }
static void focus_never(int on) { if (C.never == on) return; C.never = on; tween_to(&C.nvA, on ? 1 : 0, 0.2f, EASE_CSS_EASE); orbs_push(&C.co, on ? ORB_DOWN : ORB_UP, 0.35f); }
static int key(int k) {
  if (C.closing) return 1;
  if (k == K_BACK) close_card(0);
  else if (k == K_OK) { orbs_push(&C.co, ORB_OK, 0.6f); if (C.never) hit_never(0, 0); else hit_send(0, 0); }
  else if (k == K_DOWN && !C.never) focus_never(1);
  else if (k == K_UP && C.never) focus_never(0);
  else nudge_start(&C.nudge, k);
  return 1; }
static void tick(float dt) { tween_tick(&C.in, dt); tween_tick(&C.nvA, dt); nudge_tick(&C.nudge, dt); sglass_tick(&glass, dt);
  orbs_step(&C.co, dt, 0, C.closing ? 1.6f : 1 + (1 - C.in.v) * 0.8f, 2.6f); if (C.closing && app_now() - C.closeAt > 0.34) finish(); }
static float never_w(void) { return key_hint(-9999, -9999, K_DOWN, T("Never ask again"), 0, 0) + 24; }
static float hints_w(void) { return key_hint(-9999, -9999, K_OK, T("Send reports"), 0, 0) + HGAP + key_hint(-9999, -9999, K_BACK, T("Not now"), 0, 0) + HGAP + never_w(); }
static float stag(double t, int k) { float e = (float)((t - 0.06 - 0.07 * k) / 0.38); e = e < 0 ? 0 : e > 1 ? 1 : e; return ease_apply(EASE_OUT, e); }
static void draw(void) {
  if (!C.open) return;
  float a = ease_apply(EASE_OUT, C.in.v); int rtl = app_rtl(), al = rtl ? ALIGN_RIGHT : ALIGN_LEFT; double t = C.closing ? 9 : app_now() - C.openAt;
  gfx_opacity_push(a); sglass_draw(&glass, 0, 0, SB_W, SB_H, 0); gfx_rect(0, 0, SB_W, SB_H, col_alpha(PAGE, 0.86f)); orbs_draw(&C.co, 0.9f); gfx_opacity_pop();
  float x = SB_W / 2 - CW / 2, y = SB_H / 2 - CH / 2, sc = 0.965f + 0.035f * a;
  gfx_opacity_push(a); gfx_scale_push(sc, sc, SB_W / 2, SB_H / 2);
  gfx_shadow(x, y + 24, CW, CH, 44, 60, BLACK_A(120)); gfx_rrect(x, y, CW, CH, 44, RGBA(30, 26, 44, 220)); orbs_draw_in(&C.co, 0.35f, x, y, CW, CH, 44); gfx_rrect_v(x, y, CW, CH, 44, WHITE_A(22), WHITE_A(4)); gfx_ring(x, y, CW, CH, 44, 1.2f, WHITE_A(40));
  float pad = 120, tx = rtl ? x + CW - pad : x + pad; const char *tt = title_t(), *ln = line_t();
  int n1 = text_wrap_count(tt, TW, 2, TPX, 800, -0.5f), n2 = text_wrap_count(ln, TW, 3, MPX, 500, 0); if (n1 < 1) n1 = 1; if (n2 < 1) n2 = 1;
  float HH = 38 * HS, blk = ICON + 22 + n1 * TLH + 20 + n2 * MLH + 48 + HH, ty = y + CH / 2 - blk / 2;
  { float e = stag(t, 0); gfx_opacity_push(e); icon_draw("g_bug", rtl ? tx - ICON : tx, ty + 8 * (1 - e), ICON, ACC2 | 0xff000000u); gfx_opacity_pop(); } ty += ICON + 22;
  { float e = stag(t, 1); gfx_opacity_push(e); text_draw_wrapped(tt, tx, ty + 10 * (1 - e), TW, 2, TPX, 800, WHITE_A(255), -0.5f, al, TLH); gfx_opacity_pop(); } ty += n1 * TLH + 20;
  { float e = stag(t, 2); gfx_opacity_push(e); text_draw_wrapped(ln, tx, ty + 10 * (1 - e), TW, 3, MPX, 500, WHITE_A(232), 0, al, MLH); gfx_opacity_pop(); } ty += n2 * MLH + 52;
  { float e = stag(t, 3); gfx_opacity_push(e); float hy = ty + HH / 2 + 10 * (1 - e), hx = tx; gfx_scale_push(HS, HS, tx, hy); float w = 0;
    gfx_opacity_push(1 - 0.45f * C.nvA.v); float sw = key_hint(hx, hy, K_OK, T("Send reports"), WHITE_A(240), rtl); gfx_opacity_pop();
    hit_add(rtl ? tx - sw * HS : tx, hy - HH / 2, sw * HS, HH, hit_send, NULL, 0, 0); w += sw + HGAP;
    float bxh = rtl ? hx - w : hx + w, bw = key_hint(bxh, hy, K_BACK, T("Not now"), WHITE_A(200), rtl);
    hit_add(rtl ? tx - (w + bw) * HS : tx + w * HS, hy - HH / 2, bw * HS, HH, hit_later, NULL, 0, 0); w += bw + HGAP;
    { const char *nl = T("Never ask again"); float nw = never_w(), nv = C.nvA.v, px0 = rtl ? hx - w - nw : hx + w, ph = 38 + 14, nx = nudge_x(&C.nudge) * (C.never ? 1 : 0) / HS;
      if (nv > 0.01f) { gfx_opacity_push(nv); gfx_rrect(px0 + nx, hy - ph / 2, nw, ph, ph / 2, acc_a(0.22f)); gfx_ring(px0 + nx, hy - ph / 2, nw, ph, ph / 2, 1.5f, ACC2 | 0xff000000u); gfx_opacity_pop(); }
      float kx = rtl ? px0 + nw - 12 : px0 + 12; uint32_t c = col_mix(WHITE_A(150), WHITE_A(255), nv);
      if (nv < 0.99f) { gfx_opacity_push(1 - nv); key_hint(kx + nx, hy, K_DOWN, nl, c, rtl); gfx_opacity_pop(); }
      if (nv > 0.01f) { gfx_opacity_push(nv); key_hint(kx + nx, hy, K_OK, nl, c, rtl); gfx_opacity_pop(); }
      hit_add(rtl ? tx - (w + nw) * HS : tx + w * HS, hy - ph / 2 * HS, nw * HS, ph * HS, hit_never, NULL, 0, 0); }
    gfx_scale_pop(); gfx_opacity_pop(); }
  gfx_scale_pop(); gfx_opacity_pop(); }
static Screen card = { NULL, NULL, key, tick, draw, NULL, NULL, NULL };

/* development: SB_CRASHCARD_FIT=1: every language's words measured against the card (the title in 2 lines, the line
   in 3, the keys' hints in one row); prints each that does not fit, then the count */
int crashcard_fit_check(const char *assetDir) {
  int bad = 0, n = i18n_lang_count();
  for (int i = 0; i < n; i++) { const char *lc = i18n_lang_code(i); i18n_init(assetDir, lc);
    int l1 = text_wrap_count(title_t(), TW, 9, TPX, 800, -0.5f), l2 = text_wrap_count(line_t(), TW, 9, MPX, 500, 0); float hw = hints_w() * HS;
    int miss = strcmp(lc, "en") && (!strcmp(title_t(), "Cine closed unexpectedly") || !strcmp(T("Send reports"), "Send reports") || !strcmp(T("Not now"), "Not now") || !strcmp(T("Never ask again"), "Never ask again"));
    if (l1 > 2 || l2 > 3 || hw > CW - 2 * 120 || miss) { bad++; fprintf(stderr, "[fit] %s: title %d lines, message %d lines, keys %.0f of %.0f px%s\n", lc, l1, l2, hw, CW - 240, miss ? ", words not translated" : ""); } }
  fprintf(stderr, "[fit] crash card: %d of %d languages don't fit\n", bad, n); return bad; }
