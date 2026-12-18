/* Taste's moments (see tastectx.h) */
#include "core/tastectx.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

int tc_label(int series, int runtime, int continued, int firstEp, int rewatch, int familyGenre) {
  if (series && continued) return TM_KEEP;
  if (series && firstEp) return TM_NEWSERIES;
  if (rewatch) return TM_EASY;
  if (familyGenre) return TM_FAMILY;
  if (runtime > 0 && runtime <= 35) return TM_QUICK;
  if (!series && runtime >= 100) return TM_FILMNIGHT;
  if (!series && runtime > 0 && runtime < 95) return TM_SHORT;
  return TM_UNWIND; }
static int weekend_eve(const TcCtx *c) { return ((c->wday == 5 || c->wday == 6) && c->hour >= 18) || (c->wday == 0 && c->hour >= 15 && c->hour < 21); }
int tc_table(const TcCtx *c) {
  if (c->sitting >= 2) return TM_KEEP;
  if (c->seriesDoneDays <= 3 && !c->showOn) return TM_NEWSERIES;
  if (c->filmTonight) return TM_ELSE;
  if (c->browseMin >= 3) return TM_SURPRISE;
  if (c->dev == 1 && c->wday >= 1 && c->wday <= 5 && ((c->hour >= 7 && c->hour < 9) || (c->hour >= 17 && c->hour < 19) || (c->hour >= 12 && c->hour < 14))) return TM_QUICK;
  if (c->wday >= 1 && c->wday <= 5 && c->hour >= 18 && c->hour < 22 && !(c->wday == 5)) return TM_UNWIND;
  if (weekend_eve(c)) return TM_FILMNIGHT;
  if ((c->wday == 0 || c->wday == 6) && c->hour >= 9 && c->hour < 18 && (c->family || c->multi)) return TM_FAMILY;
  if (c->hour >= 23 || c->hour < 4) return TM_SHORT;
  if (c->hour < 11) return TM_EASY;
  return TM_UNWIND; }

/* the features the counting model uses, each a small set of values */
#define NF 9
static int feat(const TcCtx *c, int f) {
  switch (f) {
    case 0: return c->hour < 6 ? 0 : c->hour < 11 ? 1 : c->hour < 14 ? 2 : c->hour < 18 ? 3 : c->hour < 23 ? 4 : 5;
    case 1: return c->wday >= 1 && c->wday <= 4 ? 0 : c->wday == 5 ? 1 : c->wday == 6 ? 2 : 3;
    case 2: return c->dev < 0 || c->dev > 2 ? 0 : c->dev;
    case 3: return c->gapH < 1 ? 0 : c->gapH < 24 ? 1 : 2;
    case 4: return c->prevEnd < 0 || c->prevEnd > 3 ? 0 : c->prevEnd;
    case 5: return c->sitting <= 0 ? 0 : c->sitting == 1 ? 1 : 2;
    case 6: return c->showOn ? 1 : 0;
    case 7: return c->newEp ? 1 : 0;
    default: return c->prevKind < 0 || c->prevKind > 2 ? 0 : c->prevKind; } }
static const int NV[NF] = { 6, 4, 3, 3, 4, 3, 2, 2, 3 };
static int learnable(int m) { return m != TM_ELSE && m != TM_SURPRISE; }
void tc_predict(const TcStart *s, int n, const TcCtx *c, float *p) {
  /* counts with add-one smoothing; the table's guess as the prior, fading as starts are learnt (8 starts weigh as much) */
  float cnt[TM_N] = { 0 }; static float fc[TM_N][NF][6]; memset(fc, 0, sizeof fc); int tot = 0;
  for (int i = 0; i < n; i++) { int L = s[i].label; if (L < 0 || L >= TM_N) continue; cnt[L]++; tot++; for (int f = 0; f < NF; f++) fc[L][f][feat(&s[i].c, f)]++; }
  float lp[TM_N], mx = -1e30f;
  for (int L = 0; L < TM_N; L++) { if (!learnable(L)) { lp[L] = -1e30f; continue; } float l = logf((cnt[L] + 0.5f) / (tot + 0.5f * TM_N));
    for (int f = 0; f < NF; f++) l += logf((fc[L][f][feat(c, f)] + 1) / (cnt[L] + NV[f])); lp[L] = l; if (l > mx) mx = l; }
  float z = 0; for (int L = 0; L < TM_N; L++) { p[L] = lp[L] > -1e29f ? expf(lp[L] - mx) : 0; z += p[L]; } for (int L = 0; L < TM_N; L++) p[L] = z > 0 ? p[L] / z : 0;
  float k = tot / (tot + 8.0f); int g = tc_table(c); for (int L = 0; L < TM_N; L++) p[L] = k * p[L] + (1 - k) * (L == g ? 1.0f : 0); }
int tc_moment(const TcStart *s, int n, const TcCtx *c, float *p) {
  float q[TM_N]; float *pp = p ? p : q; tc_predict(s, n, c, pp);
  /* the situations that are facts, not habits, win as the table says: mid-binge, a series just ended, a film tonight, browsing long */
  int g = tc_table(c); if (g == TM_KEEP || g == TM_ELSE || g == TM_SURPRISE || (g == TM_NEWSERIES && pp[TM_KEEP] < 0.5f)) return g;
  int b = 0; for (int L = 1; L < TM_N; L++) { if (L == TM_KEEP && !c->showOn) continue; if (L == TM_FAMILY && !(c->family || c->multi)) continue; if (pp[L] > pp[b] || (b == TM_KEEP && !c->showOn)) b = L; }
  return b; }
int tc_chips(const TcCtx *c, int chosen, int *out, int max) {
  int order[] = { TM_KEEP, TM_FILMNIGHT, TM_QUICK, TM_NEWSERIES, TM_FAMILY, TM_SURPRISE }, n = 0; if (max > 6) max = 6;
  out[n++] = chosen;
  for (unsigned i = 0; i < sizeof order / sizeof *order && n < max; i++) { int m = order[i]; if (m == chosen) continue; if (m == TM_KEEP && !c->showOn) continue; if (m == TM_FAMILY && !(c->family || c->multi)) continue; out[n++] = m; }
  return n; }
static int has_gen(const unsigned short *g, int n, int a) { for (int i = 0; i < n; i++) if (g[i] == a) return 1; return 0; }
float tc_fit(int m, int series, int rt, const unsigned short *gen, int ng, int rewatch, int continued) {
  int fam = has_gen(gen, ng, 10751) || has_gen(gen, ng, 16) || has_gen(gen, ng, 10762), horror = has_gen(gen, ng, 27), light = has_gen(gen, ng, 35) || fam || has_gen(gen, ng, 10402) || has_gen(gen, ng, 10749);
  int heavy = horror || has_gen(gen, ng, 10752) || has_gen(gen, ng, 80) || has_gen(gen, ng, 53);
  switch (m) {
    case TM_KEEP: return continued ? 1 : series ? 0.4f : 0.05f;
    case TM_NEWSERIES: return series && !continued ? 1 : 0.1f;
    case TM_ELSE: return series ? 0.6f : 0.4f;
    case TM_SURPRISE: return 0.5f;
    case TM_QUICK: return rt > 0 && rt <= 30 ? 1 : rt > 0 && rt <= 45 ? 0.5f : 0.05f;
    case TM_UNWIND: return (rt > 0 && rt <= 120 ? 0.7f : 0.3f) + (light ? 0.2f : 0) - (horror ? 0.2f : 0);
    case TM_FILMNIGHT: return !series ? (rt >= 95 ? 1 : 0.6f) : 0.15f;
    case TM_FAMILY: return horror ? 0 : fam ? 1 : light ? 0.5f : 0.15f;
    case TM_SHORT: return (rt > 0 && rt <= 95 ? 0.85f : 0.2f) + (light ? 0.15f : 0) - (heavy ? 0.1f : 0);
    default: return (rewatch ? 0.6f : 0.2f) + (light ? 0.4f : 0) - (heavy ? 0.2f : 0); } }

/* a pattern strong enough to name: among the starts in the same kind of moment (the same evening band and kind of day),
   one show started 70 % of the time over at least 5 (Sunday night is X night), or one genre (your Friday thriller) */
int tc_pattern(const TcStart *s, int n, const TcCtx *c, int *kind, char *which, size_t cap, int *genre) {
  *kind = TC_CALL_NONE; if (which && cap) which[0] = 0; if (genre) *genre = 0; int band = feat(c, 0), day = c->wday, tot = 0;
  for (int i = 0; i < n; i++) if (feat(&s[i].c, 0) == band && s[i].c.wday == day) tot++;
  if (tot < 5) return 0;
  for (int i = 0; i < n; i++) { if (feat(&s[i].c, 0) != band || s[i].c.wday != day || !s[i].id[0]) continue; int k = 0; for (int j = 0; j < n; j++) if (feat(&s[j].c, 0) == band && s[j].c.wday == day && !strcmp(s[j].id, s[i].id)) k++;
    if (k >= 5 && k * 10 >= tot * 7) { *kind = TC_CALL_NIGHT; if (which) snprintf(which, cap, "%s", s[i].id); return 1; } }
  for (int i = 0; i < n; i++) { if (feat(&s[i].c, 0) != band || s[i].c.wday != day || !s[i].genre) continue; int k = 0; for (int j = 0; j < n; j++) if (feat(&s[j].c, 0) == band && s[j].c.wday == day && s[j].genre == s[i].genre) k++;
    if (k >= 5 && k * 10 >= tot * 7) { *kind = TC_CALL_GENRE; if (genre) *genre = s[i].genre; return 1; } }
  return 0; }

void tc_order(TcItem *it, int n, const float *p, int moment) {
  if (n <= 1) return; float top = it[0].score, bot = it[0].score; for (int i = 1; i < n; i++) { if (it[i].score > top) top = it[i].score; if (it[i].score < bot) bot = it[i].score; } float span = top - bot > 1e-3f ? top - bot : 1;
  float *s = malloc(sizeof(float) * (size_t)n);
  for (int i = 0; i < n; i++) { float fit = 0; if (p) for (int L = 0; L < TM_N; L++) if (p[L] > 0) fit += p[L] * tc_fit(L, it[i].series, it[i].runtime, it[i].gen, it[i].ng, it[i].rewatch, it[i].continued);
    float fm = moment >= 0 ? tc_fit(moment, it[i].series, it[i].runtime, it[i].gen, it[i].ng, it[i].rewatch, it[i].continued) : 0; s[i] = (it[i].score - bot) / span + 0.8f * fit + 0.5f * fm; }
  for (int i = 1; i < n; i++) { float v = s[i]; TcItem q = it[i]; int k = i - 1; while (k >= 0 && s[k] < v) { s[k + 1] = s[k]; it[k + 1] = it[k]; k--; } s[k + 1] = v; it[k + 1] = q; }
  free(s); }

int tc_rest_asleep(const TcRest *r, double now) { return !r->opened && r->sleep > now; }
int tc_rest_shown(TcRest *r, double now) {
  if (r->opened || tc_rest_asleep(r, now)) return tc_rest_asleep(r, now);
  if (!r->first || now - r->first > 14 * 86400.0) { r->first = now; r->days = 0; } /* (a new fortnight) */
  if ((long)(r->last / 86400.0) != (long)(now / 86400.0)) { r->days++; r->last = now; if (r->days >= 5) r->sleep = now + 90 * 86400.0; }
  return tc_rest_asleep(r, now); }
