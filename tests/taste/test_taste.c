/* tests/taste: Taste's engine (src/core/tastegraph.c) and moments (src/core/tastectx.c).
   1. Fixed histories on a made-up graph, no network: the same history gives the same picks; Not for me and its film
      series are never picked; a disliked title's neighbourhood goes down; the moments and the named patterns.
   2. The replay (SB_TASTE_REPLAY=<a state.json with a library>): each title started is hidden in turn, the history
      before it given to ours and to the fork-style baseline; counted: "would like it" (in the top 20) and "starts it now"
      (in the row's first five at that moment), and the moment chosen against the kind of title started. The graph's
      facts come from TMDB once (SB_TASTE_LIVE=1 and TMDB_API_KEY) and are kept in build/taste-replay-graph.json.
      Prints counts only, never a title. */
#include "core/tastegraph.h"
#include "core/tastectx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <curl/curl.h>
#include <pthread.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); } } while (0)

/* ---- a made-up graph: details answers written by hand ---- */
static cJSON *det(int id, int tv, const char *imdb, float vote, int votes, float pop, int year, int rt, const char *lang, int coll, const int *gen, int ng, const int *kw, int nk, const int *rec, int nr) {
  cJSON *d = cJSON_CreateObject(); cJSON_AddNumberToObject(d, "id", id); char nm[32]; snprintf(nm, sizeof nm, "T%d", id); cJSON_AddStringToObject(d, tv ? "name" : "title", nm);
  cJSON_AddStringToObject(d, "imdb_id", imdb); cJSON_AddStringToObject(d, "poster_path", "/p.jpg"); cJSON_AddNumberToObject(d, "vote_average", vote); cJSON_AddNumberToObject(d, "vote_count", votes); cJSON_AddNumberToObject(d, "popularity", pop);
  char rd[16]; snprintf(rd, sizeof rd, "%d-06-01", year); cJSON_AddStringToObject(d, tv ? "first_air_date" : "release_date", rd); cJSON_AddNumberToObject(d, "runtime", rt); cJSON_AddStringToObject(d, "original_language", lang);
  if (coll) { cJSON *c = cJSON_AddObjectToObject(d, "belongs_to_collection"); cJSON_AddNumberToObject(c, "id", coll); }
  cJSON *g = cJSON_AddArrayToObject(d, "genres"); for (int i = 0; i < ng; i++) { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "id", gen[i]); cJSON_AddItemToArray(g, o); }
  cJSON *k = cJSON_AddObjectToObject(d, "keywords"), *ka = cJSON_AddArrayToObject(k, "keywords"); for (int i = 0; i < nk; i++) { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "id", kw[i]); cJSON_AddItemToArray(ka, o); }
  cJSON *r = cJSON_AddObjectToObject(d, "recommendations"), *ra = cJSON_AddArrayToObject(r, "results"); for (int i = 0; i < nr; i++) { cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "id", rec[i]); cJSON_AddNumberToObject(o, "vote_average", 7); cJSON_AddNumberToObject(o, "vote_count", 500); cJSON_AddItemToArray(ra, o); }
  return d; }
/* two neighbourhoods: films 1-20 (space, keyword 900) and 101-120 (romance, keyword 901); 21 and 22 a film series (coll 7) inside the first */
static void made_up(TgGraph *g) {
  tg_init(g);
  for (int i = 1; i <= 22; i++) { int rec[8], nr = 0; for (int k = 1; k <= 8; k++) { int j = ((i + k * 3) % 20) + 1; if (j != i) rec[nr++] = j; } if (i == 5) { rec[0] = 21; rec[1] = 22; }
    int gen[] = { 878, 12 }, kw[] = { 900, 1000 + i }; char im[16]; snprintf(im, sizeof im, "tt%07d", i); cJSON *d = det(i, 0, im, 7.2f, 2000, 30, 2010, 120, "en", i >= 21 ? 7 : 0, gen, 2, kw, 2, rec, nr);
    tg_take_details(g, i * 2, d, 1e9); cJSON_Delete(d); }
  for (int i = 101; i <= 120; i++) { int rec[8], nr = 0; for (int k = 1; k <= 8; k++) { int j = 100 + ((i + k * 3) % 20) + 1; if (j != i) rec[nr++] = j; } if (i == 101) rec[7] = 3; /* (one bridge to the other side) */
    int gen[] = { 10749, 18 }, kw[] = { 901, 1000 + i }; char im[16]; snprintf(im, sizeof im, "tt%07d", i); cJSON *d = det(i, 0, im, 7.0f, 1500, 25, 2012, 110, "en", 0, gen, 2, kw, 2, rec, nr);
    tg_take_details(g, i * 2, d, 1e9); cJSON_Delete(d); } }
static void seed(TasteSeed *s, const char *id, float w, double t) { snprintf(s->id, sizeof s->id, "%s", id); s->ty = 'm'; s->w = w; s->t = t; }
static int in_picks(const TgOut *o, int code, int top) { for (int i = 0; i < o->n && i < top; i++) if (o->p[i].code == code) return i + 1; return 0; }
static void fixed_tests(void) {
  TgGraph g; made_up(&g); TasteSeed s[8]; int ns = 0;
  seed(&s[ns++], "tt0000001", 6, 100); seed(&s[ns++], "tt0000002", 3, 90); seed(&s[ns++], "tt0000003", 1, 80); seed(&s[ns++], "tt0000004", 4, 70);
  char excl[4][16] = { "tt0000001", "tt0000002", "tt0000003", "tt0000004" };
  TgInput in; memset(&in, 0, sizeof in); in.seeds = s; in.nseeds = ns; in.excl = (const char (*)[16])excl; in.nexcl = 4; in.seedsMax = 20; in.rerank = 100; in.factsMax = 1000; in.atOnce = 1; in.now = 2e9;
  TgOut a, b; tg_build(&g, &in, NULL, NULL, &a, NULL); tg_build(&g, &in, NULL, NULL, &b, NULL);
  CHECK(a.n > 5, "picks made (%d)", a.n); int same = a.n == b.n; for (int i = 0; same && i < a.n; i++) same = a.p[i].code == b.p[i].code; CHECK(same, "same history, same picks");
  int space = 0; for (int i = 0; i < a.n && i < 5; i++) space += a.p[i].code < 100; CHECK(space >= 4, "the loved side first (%d of 5)", space);
  for (int i = 0; i < a.n; i++) CHECK(a.p[i].code != 2 && a.p[i].code != 4 && a.p[i].code != 6 && a.p[i].code != 8, "a watched title never picked");
  int c21 = in_picks(&a, 42, 120), c22 = in_picks(&a, 44, 120); CHECK(!(c21 && c22), "one per film series");
  /* Not for me: the film and its series never shown, its neighbourhood lower */
  seed(&s[ns++], "tt0000021", -3, 110); char excl2[5][16] = { "tt0000001", "tt0000002", "tt0000003", "tt0000004", "tt0000021" }; in.excl = (const char (*)[16])excl2; in.nexcl = 5; in.nseeds = ns;
  TgOut c; tg_build(&g, &in, NULL, NULL, &c, NULL);
  CHECK(!in_picks(&c, 42, 120) && !in_picks(&c, 44, 120), "Not for me and its film series never picked");
  { float before = 0, after = 0; for (int i = 0; i < a.n; i++) if (a.p[i].code == 10) before = a.p[i].score; for (int i = 0; i < c.n; i++) if (c.p[i].code == 10) after = c.p[i].score; CHECK(after < before, "a disliked title's neighbour goes down (%.3f -> %.3f)", before, after); }
  /* never picked: a title not out yet, an adult one, one without a poster */
  { int rec2[3] = { 7, 9, 11 }; int gen[] = { 878 }, kw[] = { 900 };
    cJSON *u = det(200, 0, "tt0000200", 8, 3000, 90, 2040, 120, "en", 0, gen, 1, kw, 1, rec2, 3); tg_take_details(&g, 400, u, 2e9); cJSON_Delete(u);
    cJSON *ad = det(201, 0, "tt0000201", 8, 3000, 90, 2012, 120, "en", 0, gen, 1, kw, 1, rec2, 3); cJSON_AddTrueToObject(ad, "adult"); tg_take_details(&g, 402, ad, 2e9); cJSON_Delete(ad);
    cJSON *np = det(202, 0, "tt0000202", 8, 3000, 90, 2012, 120, "en", 0, gen, 1, kw, 1, rec2, 3); cJSON_DeleteItemFromObject(np, "poster_path"); tg_take_details(&g, 404, np, 2e9); cJSON_Delete(np);
    TgNode *s1 = tg_get(&g, 2); s1->rec[s1->nrec - 1] = 400; s1->rec[s1->nrec - 2] = 402; s1->rec[s1->nrec - 3] = 404;
    TgOut q; tg_build(&g, &in, NULL, NULL, &q, NULL); CHECK(!in_picks(&q, 400, 120) && !in_picks(&q, 402, 120) && !in_picks(&q, 404, 120), "not out yet, adult, no poster: never picked"); }
  /* the baseline: same input, a valid list too */
  TgOut d; in.nseeds = 4; in.excl = (const char (*)[16])excl; in.nexcl = 4; tg_build_baseline(&g, &in, NULL, NULL, &d, NULL); CHECK(d.n > 3, "baseline picks (%d)", d.n);
  /* the file: saved and read back, the same picks */
  cJSON *f = tg_save(&g, 1000); TgGraph h; tg_init(&h); tg_load(&h, f); cJSON_Delete(f); TgOut e; tg_build(&h, &in, NULL, NULL, &e, NULL); TgOut a2; tg_build(&g, &in, NULL, NULL, &a2, NULL);
  same = e.n == a2.n; for (int i = 0; same && i < e.n; i++) same = e.p[i].code == a2.p[i].code; CHECK(same, "facts saved and read back: same picks");
  tg_free(&h); tg_free(&g);
  /* the moments */
  TcCtx x; memset(&x, 0, sizeof x); x.gapH = 999; x.seriesDoneDays = 999; x.hour = 20; x.wday = 2; CHECK(tc_table(&x) == TM_UNWIND, "a weekday evening: Unwind");
  x.wday = 5; x.hour = 21; CHECK(tc_table(&x) == TM_FILMNIGHT, "Friday night: Film night"); x.sitting = 2; x.showOn = 1; CHECK(tc_moment(NULL, 0, &x, NULL) == TM_KEEP, "mid-binge: Keep watching");
  x.sitting = 0; x.hour = 23; x.wday = 3; CHECK(tc_table(&x) == TM_SHORT, "late: Short one"); x.hour = 8; CHECK(tc_table(&x) == TM_EASY, "morning: Easy start");
  int ch[6], nch = tc_chips(&x, TM_EASY, ch, 6); CHECK(nch <= 6 && ch[0] == TM_EASY, "chips: at most six, the chosen first");
  /* the model learns a habit the table does not know: films every weekday evening */
  TcStart st[40]; int n = 0; for (int i = 0; i < 30; i++) { memset(&st[n], 0, sizeof st[n]); st[n].c.hour = 20; st[n].c.wday = 1 + i % 4; st[n].c.gapH = 30; st[n].c.seriesDoneDays = 999; st[n].label = TM_FILMNIGHT; n++; }
  x.hour = 20; x.wday = 2; x.showOn = 0; CHECK(tc_moment(st, n, &x, NULL) == TM_FILMNIGHT, "learnt: this profile's weekday evenings are film nights");
  /* a named pattern: 6 Sunday nights of one show out of 7 */
  n = 0; for (int i = 0; i < 7; i++) { memset(&st[n], 0, sizeof st[n]); st[n].c.hour = 20; st[n].c.wday = 0; snprintf(st[n].id, 16, "%s", i < 6 ? "tt9000001" : "tt9000002"); st[n].label = TM_KEEP; n++; }
  x.wday = 0; x.hour = 20; int kind; char which[16]; int gen; CHECK(tc_pattern(st, n, &x, &kind, which, sizeof which, &gen) && kind == TC_CALL_NIGHT && !strcmp(which, "tt9000001"), "Sunday night is X night (6 of 7)");
  n = 4; CHECK(!tc_pattern(st, n, &x, &kind, which, sizeof which, &gen), "no call under 5 times");
  /* resting */
  { TcRest R; memset(&R, 0, sizeof R); double d0 = 1.8e9; int slept = 0; for (int d = 0; d < 5; d++) { tc_rest_shown(&R, d0 + d * 86400.0); tc_rest_shown(&R, d0 + d * 86400.0 + 3600); if (d < 4) CHECK(!tc_rest_asleep(&R, d0 + d * 86400.0 + 7200), "shown on %d days: still awake", d + 1); }
    slept = tc_rest_asleep(&R, d0 + 5 * 86400.0); CHECK(slept, "shown on 5 days in 14, never opened: it sleeps"); CHECK(tc_rest_asleep(&R, d0 + 80 * 86400.0) && !tc_rest_asleep(&R, d0 + 95 * 86400.0), "for 90 days, then back");
    memset(&R, 0, sizeof R); for (int d = 0; d < 5; d++) tc_rest_shown(&R, d0 + d * 4 * 86400.0); CHECK(!tc_rest_asleep(&R, d0 + 17 * 86400.0), "five days spread over 17: a new fortnight began, awake");
    memset(&R, 0, sizeof R); R.opened = 1; for (int d = 0; d < 6; d++) tc_rest_shown(&R, d0 + d * 86400.0); CHECK(!tc_rest_asleep(&R, d0 + 6 * 86400.0), "opened once: never sleeps"); }
  n = 7; for (int i = 0; i < 3; i++) snprintf(st[i].id, 16, "tt90000%02d", 10 + i); CHECK(!tc_pattern(st, n, &x, &kind, which, sizeof which, &gen) || kind != TC_CALL_NIGHT, "no call under 70 %%");
}

/* ---- the replay ---- */
typedef struct { char *b; size_t n; } Buf;
static size_t wcb(void *p, size_t s, size_t m, void *u) { Buf *b = u; size_t k = s * m; b->b = realloc(b->b, b->n + k + 1); memcpy(b->b + b->n, p, k); b->n += k; b->b[b->n] = 0; return k; }
static const char *key; static int live, nreq; static CURL *cu;
static cJSON *cache; static int cacheDirty;
static pthread_mutex_t fmu = PTHREAD_MUTEX_INITIALIZER;
static cJSON *fetch_l(const char *path, void *ud);
static cJSON *fetch(const char *path, void *ud) { pthread_mutex_lock(&fmu); cJSON *r = fetch_l(path, ud); pthread_mutex_unlock(&fmu); return r; } /* (two at a time in the engine: one handle here) */
static cJSON *fetch_l(const char *path, void *ud) {
  (void)ud; cJSON *c = cJSON_GetObjectItemCaseSensitive(cache, path); if (c) return cJSON_Duplicate(c, 1); if (!live || !key) return NULL;
  char url[1024]; snprintf(url, sizeof url, "https://api.themoviedb.org/3%s%capi_key=%s", path, strchr(path, '?') ? '&' : '?', key);
  for (int tries = 0; tries < 3; tries++) { Buf b = { 0 }; if (!cu) cu = curl_easy_init(); curl_easy_setopt(cu, CURLOPT_URL, url); curl_easy_setopt(cu, CURLOPT_WRITEFUNCTION, wcb); curl_easy_setopt(cu, CURLOPT_WRITEDATA, &b); curl_easy_setopt(cu, CURLOPT_TIMEOUT, 20L);
    CURLcode r = curl_easy_perform(cu); long st = 0; curl_easy_getinfo(cu, CURLINFO_RESPONSE_CODE, &st); nreq++;
    if (r == CURLE_OK && st == 200 && b.b) { cJSON *j = cJSON_Parse(b.b); free(b.b); if (j) { cJSON_AddItemToObject(cache, path, cJSON_Duplicate(j, 1)); cacheDirty++; } return j; }
    free(b.b); if (st == 404) { cJSON_AddItemToObject(cache, path, cJSON_CreateObject()); return NULL; } struct timespec ts = { 1, 0 }; nanosleep(&ts, NULL); }
  return NULL; }
static double iso(const char *s) { struct tm t; memset(&t, 0, sizeof t); if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) < 3) return 0; t.tm_year -= 1900; t.tm_mon--; return (double)timegm(&t); }
typedef struct { char id[16]; char ty; double t; float w; int finished, rewatch; double watchedMin; } H;
static int hcmp(const void *a, const void *b) { const H *x = a, *y = b; return x->t < y->t ? -1 : x->t > y->t; }
static void save_cache(const char *cp) { if (!cacheDirty) return; char *t = cJSON_PrintUnformatted(cache); FILE *f = fopen(cp, "wb"); if (f) { fputs(t, f); fclose(f); } free(t); cacheDirty = 0; }
static void replay(const char *statePath) {
  FILE *f = fopen(statePath, "rb"); if (!f) { fprintf(stderr, "replay: no file\n"); return; } fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); char *t = malloc((size_t)L + 1); if (fread(t, 1, (size_t)L, f) != (size_t)L) {} t[L] = 0; fclose(f);
  cJSON *st = cJSON_Parse(t); free(t); const cJSON *lib = cJSON_GetObjectItemCaseSensitive(st, "lib"), *e; H *h = calloc(2000, sizeof(H)); int nh = 0;
  cJSON_ArrayForEach(e, lib) { if (nh >= 2000) break; const char *id = cJSON_GetObjectItemCaseSensitive(e, "_id") ? cJSON_GetObjectItemCaseSensitive(e, "_id")->valuestring : e->string; const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(e, "type"));
    if (!id || strncmp(id, "tt", 2) || strlen(id) >= 16 || !ty || (strcmp(ty, "movie") && strcmp(ty, "series"))) continue; const cJSON *s = cJSON_GetObjectItemCaseSensitive(e, "state");
    double ow = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(s, "overallTimeWatched")), du = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(s, "duration")), tw = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(s, "timesWatched")), fw = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(s, "flaggedWatched"));
    if (isnan(ow)) ow = 0; if (isnan(du)) du = 0; if (isnan(tw)) tw = 0; if (isnan(fw)) fw = 0;
    double lw = iso(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(s, "lastWatched"))); if (!lw || ow < 10 * 60000.0) continue; /* (a start: watched past 10 minutes) */
    H *x = &h[nh++]; snprintf(x->id, 16, "%s", id); x->ty = ty[0] == 's' ? 's' : 'm'; x->t = lw; x->watchedMin = ow / 60000.0;
    x->finished = x->ty == 'm' ? (tw > 0 || fw > 0 || (du > 0 && ow >= 0.9 * du)) : ow >= 90 * 60000.0; x->rewatch = x->ty == 'm' && tw >= 2;
    x->w = x->rewatch ? 4 : x->finished ? 1 : (x->ty == 'm' && du > 0 && ow < 0.2 * du) ? -1 : 0.5f; }
  cJSON_Delete(st); qsort(h, (size_t)nh, sizeof(H), hcmp); fprintf(stderr, "replay: %d starts in the history\n", nh); if (nh < 15) { free(h); return; }
  const char *cp = "build/taste-replay-graph.json"; { FILE *c = fopen(cp, "rb"); if (c) { fseek(c, 0, SEEK_END); long n = ftell(c); fseek(c, 0, SEEK_SET); char *b = malloc((size_t)n + 1); if (fread(b, 1, (size_t)n, c) != (size_t)n) {} b[n] = 0; fclose(c); cache = cJSON_Parse(b); free(b); } if (!cache) cache = cJSON_CreateObject(); }
  TgGraph g; tg_init(&g); TasteSeed *seeds = calloc((size_t)nh, sizeof(TasteSeed)); char (*excl)[16] = calloc((size_t)nh, 16); TcStart *starts = calloc((size_t)nh, sizeof(TcStart));
  for (int i = 0; i < nh; i++) { snprintf(seeds[i].id, 16, "%s", h[i].id); seeds[i].ty = h[i].ty; seeds[i].w = h[i].w; seeds[i].t = h[i].t; }
  static int aw[2][8000], naw[2]; { FILE *af = fopen("assets/awards.json", "rb"); if (af) { char *ab = malloc(200000); size_t an = fread(ab, 1, 199999, af); ab[an] = 0; fclose(af); cJSON *aj = cJSON_Parse(ab); free(ab);
      for (int L = 0; L < 2; L++) { const cJSON *e2; cJSON_ArrayForEach(e2, cJSON_GetObjectItemCaseSensitive(aj, L ? "n" : "w")) if (naw[L] < 8000) aw[L][naw[L]++] = atoi(e2->valuestring + 2); for (int a1 = 1; a1 < naw[L]; a1++) { int v = aw[L][a1], b1 = a1 - 1; while (b1 >= 0 && aw[L][b1] > v) { aw[L][b1 + 1] = aw[L][b1]; b1--; } aw[L][b1 + 1] = v; } } cJSON_Delete(aj); } }
  TgInput in; memset(&in, 0, sizeof in); in.awW = aw[0]; in.nawW = naw[0]; in.awN = aw[1]; in.nawN = naw[1]; in.seedsMax = 20; in.rerank = 100; in.factsMax = 100000; in.atOnce = 2; in.now = h[nh - 1].t + 86400;
  tg_resolve(&g, seeds, nh, fetch, NULL, NULL); save_cache(cp);
  { int *codes = calloc((size_t)nh, sizeof(int)), nc = 0; for (int i = 0; i < nh; i++) { int c = tg_find(&g, h[i].id); if (c > 0) codes[nc++] = c; } tg_expand(&g, codes, nc, &in, fetch, NULL, NULL); free(codes); save_cache(cp); } /* (each title started: its facts, for its kind and as a seed later) */
  int momRaw = 0, kindOk = 0; int diag[2][2] = { { 0 } }; int steps = 0, wl[2] = { 0 }, sn[2] = { 0 }, mom = 0, momN = 0, trend[4][3] = { { 0 } }; const int from = 10;
  for (int i = from; i < nh; i++) {
    int hc = tg_find(&g, h[i].id); TgNode *hn = hc > 0 ? tg_get(&g, hc) : NULL; if (!hn || !hn->expanded) continue;
    in.seeds = seeds; in.nseeds = i; for (int k = 0; k < i; k++) snprintf(excl[k], 16, "%s", h[k].id); in.excl = (const char (*)[16])excl; in.nexcl = i; in.now = h[i].t;
    time_t tt = (time_t)h[i].t; struct tm lt; localtime_r(&tt, &lt); in.month = lt.tm_mon + 1; in.mday = lt.tm_mday;
    TcCtx cx; memset(&cx, 0, sizeof cx); cx.hour = lt.tm_hour; cx.wday = lt.tm_wday; cx.gapH = (float)((h[i].t - h[i - 1].t) / 3600.0); cx.prevEnd = h[i - 1].finished ? (h[i - 1].ty == 'm' ? 1 : 2) : 3; cx.seriesDoneDays = 999; cx.prevKind = h[i].t - h[i - 1].t < 86400.0 ? (h[i - 1].ty == 's' ? 1 : 2) : 0;
    for (int k = i - 1; k >= 0 && h[i].t - h[k].t < 3 * 86400.0; k--) if (h[k].ty == 's' && h[k].finished) { cx.seriesDoneDays = (float)((h[i].t - h[k].t) / 86400.0); break; }
    for (int k = i - 1; k >= 0 && h[i].t - h[k].t < 6 * 3600.0; k--) if (h[k].ty == 'm' && h[k].finished && lt.tm_hour >= 17) cx.filmTonight = 1;
    for (int k = i - 1; k >= 0 && h[i].t - h[k].t < 30 * 86400.0; k--) if (h[k].ty == 's' && !h[k].finished) cx.showOn = 1; if (h[i].ty == 's' && h[i].watchedMin >= 90) cx.showOn = 1; /* (the show itself was under way) */
    float p[TM_N]; int m = tc_moment(starts, i - from, &cx, p); in.prefMin = 0;
    { float sum = 0, cnt = 0; for (int k = 0; k < i - from; k++) if (abs(starts[k].c.hour - cx.hour) <= 1) { TgNode *o = tg_get(&g, tg_find(&g, starts[k].id)); if (o && o->runtime) { sum += o->runtime; cnt++; } } if (cnt >= 3) in.prefMin = sum / cnt; }
    int fam = 0; for (int q = 0; q < hn->ng; q++) fam |= hn->gen[q] == 10751 || hn->gen[q] == 16 || hn->gen[q] == 10762;
    int cont = h[i].ty == 's' && h[i].watchedMin >= 90; /* (a library record is the title's last session: a series watched for hours was being continued) */
    int label = tc_label(h[i].ty == 's', hn->runtime, cont, h[i].ty == 's' && !cont, h[i].rewatch, fam);
    for (int method = 0; method < 2; method++) { /* 0 ours, 1 the baseline */
      int fr[220], nf = tg_frontier(&g, &in, method == 0, fr, method == 0 ? in.rerank : 200); tg_expand(&g, fr, nf, &in, fetch, NULL, NULL);
      int rc[400], nrc = 0; if (method == 0) { nrc = tg_recent(&g, &in, fetch, NULL, rc, 400, NULL, NULL); in.recent = rc; in.nrecent = nrc; }
      in.only = fr; in.nonly = nf; TgOut o; if (method == 0) tg_build(&g, &in, NULL, NULL, &o, NULL); else tg_build_baseline(&g, &in, NULL, NULL, &o, NULL); in.only = NULL; in.nonly = 0; in.recent = NULL; in.nrecent = 0;
      int r20 = in_picks(&o, hc, 20); if (r20) wl[method]++;
      if (getenv("SB_TASTE_DIAG")) { int inF = 0; for (int q = 0; q < nf; q++) inF |= fr[q] == hc; if (method == 0) for (int q = 0; q < nrc; q++) inF |= rc[q] == hc; int rk = in_picks(&o, hc, 120); int inR = 0; for (int q = 0; q < nrc; q++) inR |= rc[q] == hc; struct tm rr; memset(&rr, 0, sizeof rr); double age = -1; if (hn->rel[0] && sscanf(hn->rel, "%d-%d-%d", &rr.tm_year, &rr.tm_mon, &rr.tm_mday) == 3) { rr.tm_year -= 1900; rr.tm_mon--; age = (h[i].t - (double)timegm(&rr)) / 86400.0; } fprintf(stderr, "diag m%d: recent=%d age=%.0f %s ty=%c votes=%d vote=%.1f reached=%d rank=%d npicks=%d seeds=%d\n", method, inR, age, "", h[i].ty, hn->votes, hn->vote, inF, rk, o.n, o.seeds); if (inF) diag[method][0]++; if (rk) diag[method][1]++; }
      if (method == 0) tg_row_order(&g, o.p, o.n, p, m, NULL, 0); int r5 = in_picks(&o, hc, 5); if (r5) sn[method]++;
      int q = (i - from) * 4 / (nh - from); if (q > 3) q = 3; if (method == 0) { trend[q][0]++; trend[q][1] += r20 != 0; trend[q][2] += r5 != 0; } }
    { int am = 0; for (int L = 1; L < TM_N; L++) if (p[L] > p[am]) am = L; if (am == label) momRaw++; int lab2 = label, hk = (lab2 == TM_KEEP || lab2 == TM_NEWSERIES) ? 1 : 2, pk = (m == TM_KEEP || m == TM_NEWSERIES) ? 1 : 2; if (hk == pk) kindOk++; }
    momN++; if (m == label) mom++; if (getenv("SB_TASTE_DIAG")) fprintf(stderr, "mom label=%d pred=%d hour=%d wday=%d showOn=%d\n", label, m, cx.hour, cx.wday, cx.showOn);
    starts[i - from].c = cx; starts[i - from].label = label; snprintf(starts[i - from].id, 16, "%s", h[i].id); starts[i - from].genre = hn->ng ? hn->gen[0] : 0; starts[i - from].t = h[i].t;
    steps++; if (steps % 20 == 0) { save_cache(cp); fprintf(stderr, "replay: %d steps, %d requests so far\n", steps, nreq); } }
  save_cache(cp);
  printf("REPLAY %d starts hidden one by one (history of %d), %d TMDB requests this run\n", steps, nh, nreq);
  printf("  would like it (in the top 20):        ours %d/%d = %.1f %%   baseline %d/%d = %.1f %%\n", wl[0], steps, 100.0 * wl[0] / (steps ? steps : 1), wl[1], steps, 100.0 * wl[1] / (steps ? steps : 1));
  printf("  starts it now (in the row's first 5): ours %d/%d = %.1f %%   baseline %d/%d = %.1f %%\n", sn[0], steps, 100.0 * sn[0] / (steps ? steps : 1), sn[1], steps, 100.0 * sn[1] / (steps ? steps : 1));
  if (getenv("SB_TASTE_DIAG")) printf("  reached: ours %d baseline %d; anywhere in picks: ours %d baseline %d\n", diag[0][0], diag[1][0], diag[0][1], diag[1][1]);
  printf("  moment chosen = kind started:         %d/%d = %.1f %%  (the model alone %.1f %%; series or film right %.1f %%)\n", mom, momN, 100.0 * mom / (momN ? momN : 1), 100.0 * momRaw / (momN ? momN : 1), 100.0 * kindOk / (momN ? momN : 1));
  printf("  trend (ours, by quarter of the history): "); for (int q = 0; q < 4; q++) printf("Q%d top20 %.0f %% first5 %.0f %%  ", q + 1, 100.0 * trend[q][1] / (trend[q][0] ? trend[q][0] : 1), 100.0 * trend[q][2] / (trend[q][0] ? trend[q][0] : 1)); printf("\n");
  free(h); free(seeds); free(excl); free(starts); tg_free(&g); cJSON_Delete(cache); }


/* ---- made-up viewers with weekly habits (SB_TASTE_PERSONA=1): their titles from TMDB's genre lists (never its
   recommendation graph), started on a fixed pattern over ten weeks; each start hidden in turn as in the replay ---- */
typedef struct { const char *name; struct { int wday, hour; int tv; const char *genres, *lang; int eps; } slot[6]; int nslot; } Persona;
static const Persona PERS[3] = {
  { "crime nights", { { 1, 21, 1, "80", NULL, 3 }, { 2, 21, 1, "80", NULL, 3 }, { 3, 22, 1, "80", NULL, 2 }, { 5, 21, 0, "53|80", NULL, 1 }, { 6, 21, 0, "53|80", NULL, 1 }, { 0, 16, 0, "35", NULL, 1 } }, 6 },
  { "family weekends", { { 1, 19, 1, "35", NULL, 2 }, { 3, 19, 1, "35", NULL, 2 }, { 5, 20, 0, "35", NULL, 1 }, { 6, 10, 0, "16|10751", NULL, 1 }, { 0, 16, 0, "10751", NULL, 1 }, { 4, 19, 1, "35", NULL, 1 } }, 6 },
  { "anime and sci-fi", { { 1, 23, 1, "16", "ja", 2 }, { 2, 23, 1, "16", "ja", 2 }, { 4, 23, 1, "16", "ja", 2 }, { 6, 20, 0, "878", NULL, 1 }, { 0, 20, 0, "878", NULL, 1 }, { 3, 23, 1, "16", "ja", 1 } }, 6 } };
static void personas(void) {
  TgGraph g; tg_init(&g); int totN[2] = { 0 }, wl[2] = { 0 }, sn[2] = { 0 }, mom = 0, momN = 0, kindOk = 0, late = 0, lateOk = 0;
  for (int pi = 0; pi < 3; pi++) { const Persona *P = &PERS[pi];
    /* each slot's pool of titles: TMDB discover by its genres (and language), the most voted first */
    int pool[6][40], npool[6] = { 0 }, used[6] = { 0 }, epsLeft[6] = { 0 }, curShow[6] = { 0 };
    for (int k = 0; k < P->nslot; k++) { char path[300]; snprintf(path, sizeof path, "/discover/%s?with_genres=%s%s%s&sort_by=vote_count.desc&vote_count.gte=300%s", P->slot[k].tv ? "tv" : "movie", P->slot[k].genres, P->slot[k].lang ? "&with_original_language=" : "", P->slot[k].lang ? P->slot[k].lang : "", P->slot[k].tv ? "" : "&with_runtime.gte=80");
      for (int pg = 1; pg <= 2; pg++) { char pp[320]; snprintf(pp, sizeof pp, "%s&page=%d", path, pg); cJSON *j = fetch(pp, NULL); const cJSON *e; cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "results")) if (npool[k] < 40) pool[k][npool[k]++] = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(e, "id")) * 2 + P->slot[k].tv; cJSON_Delete(j); }
      /* (shuffled by a fixed seed: not the popularity order the walk would favour) */ unsigned sd = 7u + (unsigned)(pi * 31 + k); for (int a = npool[k] - 1; a > 0; a--) { sd = sd * 1103515245u + 12345u; int b = (int)((sd >> 16) % (unsigned)(a + 1)); int t = pool[k][a]; pool[k][a] = pool[k][b]; pool[k][b] = t; } }
    { int all[240], na = 0; for (int k = 0; k < P->nslot; k++) for (int q = 0; q < npool[k]; q++) all[na++] = pool[k][q]; TgInput e0; memset(&e0, 0, sizeof e0); e0.now = 1.7e9; e0.atOnce = 2; tg_expand(&g, all, na, &e0, fetch, NULL, NULL); save_cache("build/taste-replay-graph.json"); }
    /* ten weeks of starts */
    TasteSeed seeds[400]; char excl[400][16]; TcStart st[400]; int n = 0, ne = 0; double t0 = 1735689600.0; /* (2025-01-01, a Wednesday) */
    for (int day = 0; day < 70; day++) { double dt = t0 + day * 86400.0; time_t tt = (time_t)dt; struct tm lt; gmtime_r(&tt, &lt);
      for (int k = 0; k < P->nslot; k++) { if (P->slot[k].wday != lt.tm_wday) continue;
        for (int e = 0; e < P->slot[k].eps; e++) { int code, cont = 0, first = 0; if (P->slot[k].tv) { if (epsLeft[k] <= 0) { if (used[k] >= npool[k]) break; curShow[k] = pool[k][used[k]++]; epsLeft[k] = 6; first = 1; } else cont = 1; code = curShow[k]; epsLeft[k]--; } else { if (used[k] >= npool[k]) break; code = pool[k][used[k]++]; }
          TgNode *x = tg_get(&g, code); if (!x || !x->expanded || !x->imdb[0]) continue; double ts = dt + P->slot[k].hour * 3600.0 + e * 2700.0;
          TcCtx cx; memset(&cx, 0, sizeof cx); time_t t2 = (time_t)ts; struct tm l2; gmtime_r(&t2, &l2); cx.hour = l2.tm_hour; cx.wday = l2.tm_wday; cx.gapH = n ? (float)((ts - st[n - 1].t) / 3600.0) : 999; cx.seriesDoneDays = 999; cx.sitting = e; cx.prevKind = n && ts - st[n - 1].t < 86400.0 ? (st[n - 1].label == TM_KEEP || st[n - 1].label == TM_NEWSERIES ? 1 : 2) : 0;
          for (int q = 0; q < P->nslot; q++) if (P->slot[q].tv && epsLeft[q] > 0 && curShow[q] && (q != k || cont)) cx.showOn = 1;
          int fam = 0; for (int q = 0; q < x->ng; q++) fam |= x->gen[q] == 10751 || x->gen[q] == 16 || x->gen[q] == 10762; if (P->slot[k].tv) fam = 0;
          int label = tc_label(P->slot[k].tv, x->runtime, cont, first, 0, fam);
          if (n >= 10) { float p[TM_N]; int m = tc_moment(st, n, &cx, p); momN++; mom += m == label; int hk = label == TM_KEEP || label == TM_NEWSERIES, pk = m == TM_KEEP || m == TM_NEWSERIES; kindOk += hk == pk; if (n >= 50) { late++; lateOk += m == label; }
            if (!cont) { /* a first start of a title: would it be liked, would it be started now */
              TgInput in; memset(&in, 0, sizeof in); in.seeds = seeds; in.nseeds = ne; in.excl = (const char (*)[16])excl; in.nexcl = ne; in.now = ts; in.seedsMax = 20; in.rerank = 100; in.factsMax = 100000; in.atOnce = 2; in.month = l2.tm_mon + 1; in.mday = l2.tm_mday;
              for (int method = 0; method < 2; method++) { int fr[220], nf = tg_frontier(&g, &in, method == 0, fr, method == 0 ? (getenv("SB_OURS_N") ? atoi(getenv("SB_OURS_N")) : 100) : 200); tg_expand(&g, fr, nf, &in, fetch, NULL, NULL); in.only = fr; in.nonly = nf; TgOut o;
                if (method == 0) tg_build(&g, &in, NULL, NULL, &o, NULL); else tg_build_baseline(&g, &in, NULL, NULL, &o, NULL); in.only = NULL; in.nonly = 0;
                totN[method]++; if (in_picks(&o, code, 20)) wl[method]++; if (getenv("SB_TASTE_DIAG")) { int inF = 0; for (int q = 0; q < nf; q++) inF |= fr[q] == code; fprintf(stderr, "pdiag %d m%d rank=%d inOnly=%d n=%d\n", totN[method], method, in_picks(&o, code, 120), inF, o.n); } if (method == 0) tg_row_order(&g, o.p, o.n, p, m, NULL, 0); if (in_picks(&o, code, 5)) sn[method]++; } } }
          if (n < 400) { memset(&st[n], 0, sizeof st[n]); st[n].t = ts; st[n].c = cx; st[n].label = label; snprintf(st[n].id, 16, "%s", x->imdb); st[n].genre = x->ng ? x->gen[0] : 0; n++; }
          if (!cont && ne < 400) { snprintf(seeds[ne].id, 16, "%s", x->imdb); seeds[ne].ty = P->slot[k].tv ? 's' : 'm'; seeds[ne].w = 1; seeds[ne].t = ts; snprintf(excl[ne], 16, "%s", x->imdb); ne++; } } } }
    fprintf(stderr, "persona %s: %d starts\n", P->name, n); save_cache("build/taste-replay-graph.json"); }
  printf("PERSONAS (3 made-up viewers, 10 weeks of weekly habits, titles from TMDB's genre lists)\n");
  printf("  would like it (in the top 20):        ours %d/%d = %.1f %%   baseline %d/%d = %.1f %%\n", wl[0], totN[0], 100.0 * wl[0] / (totN[0] ? totN[0] : 1), wl[1], totN[1], 100.0 * wl[1] / (totN[1] ? totN[1] : 1));
  printf("  starts it now (in the row's first 5): ours %d/%d = %.1f %%   baseline %d/%d = %.1f %%\n", sn[0], totN[0], 100.0 * sn[0] / (totN[0] ? totN[0] : 1), sn[1], totN[1], 100.0 * sn[1] / (totN[1] ? totN[1] : 1));
  printf("  moment chosen = kind started:         %d/%d = %.1f %%  (after 50 starts %.1f %%; series or film right %.1f %%)\n", mom, momN, 100.0 * mom / (momN ? momN : 1), 100.0 * lateOk / (late ? late : 1), 100.0 * kindOk / (momN ? momN : 1));
  tg_free(&g); }

int main(void) {
  fixed_tests(); printf("fixed histories: %s\n", fails ? "FAILED" : "all good");
  if (getenv("SB_TASTE_PERSONA")) { key = getenv("TMDB_API_KEY"); live = getenv("SB_TASTE_LIVE") != NULL; curl_global_init(CURL_GLOBAL_DEFAULT);
    { FILE *c = fopen("build/taste-replay-graph.json", "rb"); if (c) { fseek(c, 0, SEEK_END); long n = ftell(c); fseek(c, 0, SEEK_SET); char *b = malloc((size_t)n + 1); if (fread(b, 1, (size_t)n, c) != (size_t)n) {} b[n] = 0; fclose(c); cache = cJSON_Parse(b); free(b); } if (!cache) cache = cJSON_CreateObject(); }
    personas(); }
  const char *rp = getenv("SB_TASTE_REPLAY"); if (rp) { key = getenv("TMDB_API_KEY"); live = getenv("SB_TASTE_LIVE") != NULL; curl_global_init(CURL_GLOBAL_DEFAULT); replay(rp); }
  return fails ? 1 : 0; }
