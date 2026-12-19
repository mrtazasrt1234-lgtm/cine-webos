/* Cine: Cinemana's API answered as a Stremio addon (see cine.h). Runs on net.c's worker threads: blocking fetches,
   nothing shared but the groups list (under its lock). Ids are "cine:<nb>"; an episode's video id is its own nb. */
#include "core/cine.h"
#include "core/net.h"
#include "core/json.h"
#include "core/i18n.h"
#include "core/tmdb.h"
#include "sbkeys.h"
#include <zlib.h>
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define API "https://cinemana.shabakaty.cc/api/android/"
#define PAGE 24

int cine_is(const char *url) { return url && !strncmp(url, "cine://", 7); }

static int ar(void) { const char *l = i18n_lang(); return l && l[0] == 'a' && l[1] == 'r'; }
static cJSON *get(const char *path) {
  char url[1024]; snprintf(url, sizeof url, API "%s", path); size_t n; int st;
  unsigned char *b = net_fetch_sync(url, &n, &st, 20000); if (!b) { fprintf(stderr, "[cine] %s: %d\n", path, st); return NULL; }
  cJSON *j = cJSON_Parse((const char *)b); free(b); return j; }
/* the account: tokens shared with the main thread (cine_set_tokens), renewed here once on a 401 */
static pthread_mutex_t tMu = PTHREAD_MUTEX_INITIALIZER; static char tAt[4096], tRt[2048]; static int tRenewed;
void cine_set_tokens(const char *a, const char *r) { pthread_mutex_lock(&tMu); snprintf(tAt, sizeof tAt, "%s", a ? a : ""); snprintf(tRt, sizeof tRt, "%s", r ? r : ""); pthread_mutex_unlock(&tMu); }
int cine_take_renewed(char *a, size_t ac, char *r, size_t rc) { pthread_mutex_lock(&tMu); int k = tRenewed; if (k) { snprintf(a, ac, "%s", tAt); snprintf(r, rc, "%s", tRt); tRenewed = 0; } pthread_mutex_unlock(&tMu); return k; }
static int signed_in(void) { pthread_mutex_lock(&tMu); int k = tAt[0] != 0; pthread_mutex_unlock(&tMu); return k; }
static int renew(void) { /* the refresh token for a new pair (the website's client, as the sign-in) */
  char rt[2048]; pthread_mutex_lock(&tMu); snprintf(rt, sizeof rt, "%s", tRt); pthread_mutex_unlock(&tMu); if (!rt[0]) return 0;
  char body[2600], e[2300]; size_t n; int st; extern void cine_enc_pub(const char *, char *, size_t); cine_enc_pub(rt, e, sizeof e);
  snprintf(body, sizeof body, "scope=openid%%20earthlink.profile%%20offline_access%%20fileservice&grant_type=refresh_token&refresh_token=%s", e);
  unsigned char *b = NULL; for (int t = 0; t < 2 && !b; t++) { b = net_post_sync_body("https://account.shabakaty.cc/core/connect/token/", "Authorization: Basic TmV3LkNpbmVtYW5hLmlkOlBAc3N3b3Jk", body, "application/x-www-form-urlencoded", &n, &st, 25000); if (!b && (st < 502 || st > 504)) break; }
  cJSON *j = b ? cJSON_Parse((const char *)b) : NULL; free(b); const char *at = js_str(j, "access_token", NULL);
  fprintf(stderr, "[cine] the account's token renewed: %s\n", at ? "yes" : "no");
  if (at) { pthread_mutex_lock(&tMu); snprintf(tAt, sizeof tAt, "%s", at); if (*js_str(j, "refresh_token", "")) snprintf(tRt, sizeof tRt, "%s", js_str(j, "refresh_token", "")); tRenewed = 1; pthread_mutex_unlock(&tMu); }
  cJSON_Delete(j); return at != NULL; }
static cJSON *uget(const char *path, const char *form) { /* the account's API: the token itself in Authorization; a form POSTed when given */
  for (int t = 0; t < 2; t++) { char url[1024], h[4200]; snprintf(url, sizeof url, API "%s", path); pthread_mutex_lock(&tMu); snprintf(h, sizeof h, "Authorization: %s", tAt); pthread_mutex_unlock(&tMu); if (strlen(h) < 20) return NULL;
    size_t n; int st; unsigned char *b = form ? net_post_sync_body(url, h, form, "application/x-www-form-urlencoded", &n, &st, 20000) : net_fetch_sync_hdr(url, h, &n, &st, 20000);
    if (b) { cJSON *j = cJSON_Parse((const char *)b); if (!j) j = cJSON_CreateString((const char *)b); free(b); return j; }
    fprintf(stderr, "[cine] account %.*s: %d\n", (int)strcspn(path, "/?"), path, st); if (st != 401 || t || !renew()) return NULL; }
  return NULL; }
static const cJSON *list_of(const cJSON *j);
static const char *nb_in(const cJSON *v) { const char *n = js_str(v, "nb", NULL); if (!n && js_obj(v, "video")) n = js_str(js_obj(v, "video"), "nb", NULL); return n; }
static cJSON *uget_all(int kind, int from, int pages) { /* every page of an account list (kind 1, 2, 3; 6: Continue Watching), the newest first: a page empty or with nothing new ends it */
  cJSON *all = cJSON_CreateArray(), *seen = cJSON_CreateObject(); char path[96], form[96];
  for (int pg = from; pg < from + pages; pg++) { cJSON *j; if (kind == 6) { snprintf(path, sizeof path, "continueWatching/level/0/itemPerPage/24/page/%d", pg); j = uget(path, NULL); }
      else { snprintf(form, sizeof form, "kind=%d&pageNumber=%d&sortParam=desc&level=0", kind, pg); j = uget("history", form); }
    const cJSON *l = list_of(j), *v; int fresh = 0;
    cJSON_ArrayForEach(v, l) { const char *n = nb_in(v); if (!n || cJSON_GetObjectItemCaseSensitive(seen, n)) continue; cJSON_AddTrueToObject(seen, n); cJSON_AddItemToArray(all, cJSON_Duplicate(v, 1)); fresh++; }
    cJSON_Delete(j); if (!fresh) break; }
  cJSON_Delete(seen); fprintf(stderr, "[cine] account list %d: %d titles (from page %d)\n", kind, cJSON_GetArraySize(all), from); return all; }
static const cJSON *list_of(const cJSON *j) { /* a list answer of the account's: an array, or under data / videos / items / content */
  if (cJSON_IsArray(j)) return j; const char *k[] = { "data", "videos", "items", "content", "info" }; for (int i = 0; i < 5; i++) { const cJSON *a = js_arr(j, k[i]); if (a) return a; const cJSON *o = js_obj(j, k[i]); if (js_arr(o, "data")) return js_arr(o, "data"); } return NULL; }
static void dec(const char *s, char *out, size_t cap) { /* %XX and + */
  size_t o = 0; for (; *s && o + 1 < cap; s++) { if (*s == '%' && s[1] && s[2]) { char h[3] = { s[1], s[2], 0 }; out[o++] = (char)strtol(h, NULL, 16); s += 2; } else out[o++] = *s == '+' ? ' ' : *s; } out[o] = 0; }
static void extra_get(const char *ex, const char *name, char *out, size_t cap) { /* "a=b&c=d" */
  out[0] = 0; size_t k = strlen(name);
  for (const char *p = ex; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL)
    if (!strncmp(p, name, k) && p[k] == '=') { char v[600]; size_t l = strcspn(p + k + 1, "&"); if (l >= sizeof v) l = sizeof v - 1; memcpy(v, p + k + 1, l); v[l] = 0; dec(v, out, cap); return; } }
static void enc(const char *s, char *out, size_t cap) { static const char *hx = "0123456789ABCDEF"; size_t o = 0;
  for (; *s && o + 4 < cap; s++) { unsigned char c = (unsigned char)*s; if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~", c)) out[o++] = (char)c; else { out[o++] = '%'; out[o++] = hx[c >> 4]; out[o++] = hx[c & 15]; } } out[o] = 0; }
void cine_enc_pub(const char *s, char *out, size_t cap) { enc(s, out, cap); }
static const char *nb_of(const char *id) { return !strncmp(id, "cine:", 5) ? id + 5 : id; }
static const char *s_(const cJSON *o, const char *k) { const char *v = js_str(o, k, ""); return strcmp(v, "None") && strcmp(v, "null") ? v : ""; }
static void imdb_of(const cJSON *v, char *out, size_t cap) { const char *u = strstr(s_(v, "imdbUrlRef"), "/tt"); out[0] = 0; if (u) { size_t l = strspn(u + 1, "t0123456789"); if (l < cap) { memcpy(out, u + 1, l); out[l] = 0; } } }
static const char *title_of(const cJSON *v) { const char *a = s_(v, "ar_title"), *e = s_(v, "en_title"); return ar() && *a ? a : *e ? e : a; }
static const char *about_of(const cJSON *v) { const char *a = s_(v, "ar_content"), *e = s_(v, "en_content"); return ar() && *a ? a : *e ? e : a; }
#define IMG_HOST "https://cnth2.shabakaty.cc/"
static const char *img(const cJSON *o, const char *k, char *buf, size_t cap) { /* some answers give the picture's path alone (as Cinemana 2's imgUrl) */
  const char *v = s_(o, k); if (!*v || !strncmp(v, "http", 4)) return v; snprintf(buf, cap, IMG_HOST "%s", v[0] == '/' ? v + 1 : v); return buf; }
static int dubbed(const cJSON *v) { const char *k[] = { "ar_title", "en_title", "other_title" }; /* Cinemana names its dubbed versions so ("... مدبلج") */
  for (int i = 0; i < 3; i++) { const char *t = s_(v, k[i]); if (strstr(t, "\xd9\x85\xd8\xaf\xd8\xa8\xd9\x84\xd8\xac") || strcasestr(t, "dubbed")) return 1; }
  const cJSON *c; cJSON_ArrayForEach(c, js_arr(v, "categories")) if (strcasestr(s_(c, "en_title"), "dubbed") || strstr(s_(c, "ar_title"), "\xd9\x85\xd8\xaf\xd8\xa8\xd9\x84\xd8\xac")) return 1; /* (or its "Arabic dubbed" category) */
  return 0; }
static int is_series(const cJSON *v) { return !strcmp(s_(v, "kind"), "2"); }

/* one title as a catalog's meta preview (full: the title page's extra fields too) */
static cJSON *meta_of(const cJSON *v, int full) {
  cJSON *m = cJSON_CreateObject(); char id[64], tt[24], u[256]; const char *root = s_(v, "rootSeries");
  snprintf(id, sizeof id, "cine:%s", *root && strcmp(root, "0") ? root : s_(v, "nb")); /* (an episode in a list opens its show) */
  cJSON_AddStringToObject(m, "id", id); cJSON_AddStringToObject(m, "type", is_series(v) ? "series" : "movie");
  if (dubbed(v)) { char nm[300]; snprintf(nm, sizeof nm, "%s", title_of(v)); char *w = strstr(nm, "\xd9\x85\xd8\xaf\xd8\xa8\xd9\x84\xd8\xac"); if (!w) w = strcasestr(nm, "dubbed"); /* the word taken out of the name, said once at its end */
    if (w) { char *z = w + (strncasecmp(w, "dubbed", 6) ? 10 : 6); memmove(w, z, strlen(z) + 1); } size_t L = strlen(nm); while (L && strchr(" -()|:", nm[L - 1])) nm[--L] = 0;
    char out[340]; snprintf(out, sizeof out, "%s \xc2\xb7 %s", nm, "\xd9\x85\xd8\xaf\xd8\xa8\xd9\x84\xd8\xac"); /* (in Arabic whatever the language: the user's ask) */ cJSON_AddStringToObject(m, "name", out); }
  else cJSON_AddStringToObject(m, "name", title_of(v));
  char b1[1024], b2[1024]; const char *pm = img(v, "imgMediumThumbObjUrl", b1, sizeof b1), *pb = img(v, "imgObjUrl", b2, sizeof b2); cJSON_AddStringToObject(m, "poster", *pb && !strstr(pb, "cover") ? pb : *pm ? pm : pb); /* the full poster (1000x1500): the medium one (293x439) is smaller than a card; a banner's big picture is a wide cover, its poster the medium one */
  imdb_of(v, tt, sizeof tt);
  if (strstr(pb, "cover")) cJSON_AddStringToObject(m, "background", pb); /* (a banner's wide picture) */
  else if (*tt) { snprintf(u, sizeof u, "https://images.metahub.space/background/medium/%s/img", tt); cJSON_AddStringToObject(m, "background", u); }
  else cJSON_AddStringToObject(m, "background", pb);
  if (*tt) { snprintf(u, sizeof u, "https://images.metahub.space/logo/medium/%s/img", tt); cJSON_AddStringToObject(m, "logo", u); cJSON_AddStringToObject(m, "imdb_id", tt); }
  cJSON_AddStringToObject(m, "description", about_of(v));
  cJSON_AddStringToObject(m, "releaseInfo", s_(v, "year")); if (*s_(v, "stars") && strcmp(s_(v, "stars"), "0")) cJSON_AddStringToObject(m, "imdbRating", s_(v, "stars"));
  const cJSON *cats = js_arr(v, "categories"), *c; if (cats || dubbed(v)) { cJSON *g = cJSON_AddArrayToObject(m, "genres"); if (dubbed(v)) cJSON_AddItemToArray(g, cJSON_CreateString("\xd9\x85\xd8\xaf\xd8\xa8\xd9\x84\xd8\xac")); /* (first on the title page) */ cJSON_ArrayForEach(c, cats) { const char *n = ar() && *s_(c, "ar_title") ? s_(c, "ar_title") : s_(c, "en_title"); if (*n) cJSON_AddItemToArray(g, cJSON_CreateString(n)); } }
  if (!full) return m;
  double d = js_numstr(v, "duration", 0); if (d > 60) { snprintf(u, sizeof u, "%d min", (int)(d / 60 + 0.5)); cJSON_AddStringToObject(m, "runtime", u); }
  const char *yt = strstr(s_(v, "trailer"), "v="); if (!yt) yt = strstr(s_(v, "trailer"), "youtu.be/") ? strstr(s_(v, "trailer"), "youtu.be/") + 7 : NULL;
  if (yt) { char y[16]; size_t l = strcspn(yt + 2, "&?#/"); if (l > 0 && l < sizeof y) { memcpy(y, yt + 2, l); y[l] = 0;
      cJSON *ts = cJSON_AddArrayToObject(m, "trailers"), *t = cJSON_CreateObject(); cJSON_AddStringToObject(t, "source", y); cJSON_AddStringToObject(t, "type", "Trailer"); cJSON_AddItemToArray(ts, t); } }
  return m;
}
static cJSON *items_of(const cJSON *j) { /* a list answer: an array, or {"info": [...]} */
  if (cJSON_IsArray(j)) return (cJSON *)j; const cJSON *i = js_arr(j, "info"); return (cJSON *)i; }
static cJSON *metas_from(const cJSON *arr) {
  cJSON *o = cJSON_CreateObject(), *ms = cJSON_AddArrayToObject(o, "metas"), *v; char seen[200][16]; int ns = 0;
  if (arr) cJSON_ArrayForEach(v, arr) { if (!js_str(v, "nb", NULL) && js_obj(v, "video")) v = (cJSON *)js_obj(v, "video"); if (!js_str(v, "nb", NULL)) continue; cJSON *m = meta_of(v, 0); const char *id = js_str(m, "id", ""); int dup = 0; /* (a show's episodes come one by one: the show once) */
    for (int i = 0; i < ns; i++) if (!strcmp(seen[i], id + 5)) dup = 1;
    if (dup) { cJSON_Delete(m); continue; } if (ns < 200) snprintf(seen[ns++], 16, "%s", id + 5); cJSON_AddItemToArray(ms, m); }
  return o;
}

/* the groups (Home's curated rows): asked once in 10 minutes */
static pthread_mutex_t gMu = PTHREAD_MUTEX_INITIALIZER; static cJSON *groups; static time_t groupsAt; static int groupsAr;
static cJSON *groups_get(void) { /* a copy, the caller's */
  pthread_mutex_lock(&gMu);
  if (!groups || time(NULL) - groupsAt > 600 || groupsAr != ar()) { pthread_mutex_unlock(&gMu); char p[64]; snprintf(p, sizeof p, "videoGroups/lang/%s/level/0", ar() ? "ar" : "en"); cJSON *g = get(p);
    pthread_mutex_lock(&gMu); if (js_arr(g, "groups")) { cJSON_Delete(groups); groups = g; groupsAt = time(NULL); groupsAr = ar(); } else cJSON_Delete(g); }
  cJSON *c = groups ? cJSON_Duplicate(js_arr(groups, "groups"), 1) : NULL; pthread_mutex_unlock(&gMu); return c; }

/* Discover's languages: Cinemana filters by genre only together with a language */
static const struct { int id; const char *en, *ar; } LANGS[] = { { 9, "Arabic", "العربية" }, { 7, "English", "الإنجليزية" }, { 25, "Turkish", "التركية" }, { 23, "Korean", "الكورية" },
  { 22, "Japanese", "اليابانية" }, { 10, "Hindi", "الهندية" }, { 21, "Chinese", "الصينية" }, { 14, "Spanish", "الإسبانية" }, { 11, "French", "الفرنسية" } };
#define NLANG (int)(sizeof LANGS / sizeof LANGS[0])

static void add_cat(cJSON *cats, const char *type, const char *id, const char *name, int skip, const cJSON *genres, int search) {
  cJSON *c = cJSON_CreateObject(); cJSON_AddStringToObject(c, "type", type); cJSON_AddStringToObject(c, "id", id); cJSON_AddStringToObject(c, "name", name);
  cJSON *ex = cJSON_AddArrayToObject(c, "extra");
  if (genres) { cJSON *e = cJSON_CreateObject(); cJSON_AddStringToObject(e, "name", "genre"); cJSON_AddBoolToObject(e, "isRequired", 1); cJSON_AddItemToObject(e, "options", cJSON_Duplicate(genres, 1)); cJSON_AddItemToArray(ex, e); }
  if (search) { cJSON *e = cJSON_CreateObject(); cJSON_AddStringToObject(e, "name", "search"); cJSON_AddBoolToObject(e, "isRequired", 1); cJSON_AddItemToArray(ex, e); }
  if (skip) { cJSON *e = cJSON_CreateObject(); cJSON_AddStringToObject(e, "name", "skip"); cJSON_AddItemToArray(ex, e); }
  cJSON_AddItemToArray(cats, c); }
static cJSON *manifest(void) {
  int a = ar(); cJSON *ad = cJSON_CreateObject(), *m = cJSON_CreateObject(); cJSON_AddStringToObject(ad, "transportUrl", CINE_MANIFEST);
  cJSON_AddStringToObject(m, "id", "tv.cine.cinemana"); cJSON_AddStringToObject(m, "name", "Cinemana"); cJSON_AddStringToObject(m, "version", "1.0.0");
  const char *res[] = { "catalog", "meta", "stream", "subtitles" }, *ty[] = { "movie", "series" }; cJSON_AddItemToObject(m, "resources", cJSON_CreateStringArray(res, 4));
  cJSON_AddItemToObject(m, "types", cJSON_CreateStringArray(ty, 2)); const char *pf[] = { "cine:" }; cJSON_AddItemToObject(m, "idPrefixes", cJSON_CreateStringArray(pf, 1));
  cJSON *cats = cJSON_AddArrayToObject(m, "catalogs");
  if (signed_in()) { add_cat(cats, "movie", "acct_cw", a ? "تابع المشاهدة على سينمانا" : "Continue on Cinemana", 1, NULL, 0); add_cat(cats, "movie", "acct_later", a ? "المشاهدة لاحقاً" : "Watch Later", 1, NULL, 0);
    add_cat(cats, "movie", "acct_hist", a ? "سجل المشاهدة" : "Watch History", 1, NULL, 0); } /* the account's own rows (Cinemana 2's) */
  add_cat(cats, "movie", "featured", a ? "المميز" : "Featured", 0, NULL, 0);
  add_cat(cats, "movie", "latest", a ? "أحدث الأفلام" : "Latest Movies", 1, NULL, 0);
  add_cat(cats, "series", "latest", a ? "أحدث المسلسلات" : "Latest Series", 1, NULL, 0);
  cJSON *g = groups_get(), *x; if (g) cJSON_ArrayForEach(x, g) { /* each curated group a row, typed by most of its titles */
    const cJSON *c = js_arr(x, "content"), *v; int s = 0, n = 0; if (c) cJSON_ArrayForEach(v, c) { n++; s += is_series(v); }
    char id[48]; snprintf(id, sizeof id, "g%s", s_(x, "groupsID")); if (n) add_cat(cats, s * 2 > n ? "series" : "movie", id, s_(x, "title"), 1, NULL, 0); }
  cJSON_Delete(g);
  cJSON *cl = get(a ? "mainCategories?lang=ar" : "mainCategories?lang=en"), *gen = cJSON_CreateArray(); /* Discover: a language, its genres */
  if (cJSON_IsArray(cl)) cJSON_ArrayForEach(x, cl) cJSON_AddItemToArray(gen, cJSON_CreateString(s_(x, "title")));
  if (cJSON_GetArraySize(gen)) for (int t = 0; t < 2; t++) for (int i = 0; i < NLANG; i++) { char id[16]; snprintf(id, sizeof id, "d_%d", LANGS[i].id); add_cat(cats, ty[t], id, a ? LANGS[i].ar : LANGS[i].en, 1, gen, 0); }
  cJSON_Delete(cl); cJSON_Delete(gen);
  add_cat(cats, "movie", "search", a ? "أفلام" : "Movies", 0, NULL, 1); add_cat(cats, "series", "search", a ? "مسلسلات" : "Series", 0, NULL, 1);
  cJSON_AddItemToObject(ad, "manifest", m);
  cJSON *o = cJSON_CreateObject(), *r = cJSON_AddObjectToObject(o, "result"), *l = cJSON_AddArrayToObject(r, "addons"); cJSON_AddItemToArray(l, ad); return o;
}

static cJSON *catalog(const char *type, const char *id, const char *ex) {
  char skip_s[16], p[600], v[300]; extra_get(ex, "skip", skip_s, sizeof skip_s); int skip = atoi(skip_s), pg = skip / PAGE, ser = !strcmp(type, "series"); cJSON *j = NULL, *arr = NULL;
  if (!strncmp(id, "acct_", 5)) { /* the account's pages are 10 titles: 30 at a time, the row asks for more as it is scrolled */
    j = uget_all(!strcmp(id, "acct_cw") ? 6 : !strcmp(id, "acct_later") ? 2 : 1, skip / 10, 3);
    cJSON *o = metas_from(j); cJSON_Delete(j); return o; }
  if (!strcmp(id, "featured")) { if (skip) return metas_from(NULL); j = get("banner/level/0"); arr = items_of(j); }
  else if (!strcmp(id, "latest")) { snprintf(p, sizeof p, "%s/level/0/itemsPerPage/%d/page/%d/", ser ? "latestSeries" : "latestMovies", PAGE, pg); j = get(p); arr = items_of(j); }
  else if (id[0] == 'g') {
    if (!skip) { cJSON *g = groups_get(), *x; if (g) cJSON_ArrayForEach(x, g) if (!strcmp(s_(x, "groupsID"), id + 1)) { cJSON *o = metas_from(js_arr(x, "content")); cJSON_Delete(g); return o; } cJSON_Delete(g); }
    snprintf(p, sizeof p, "videoListPagination/groupID/%s/level/0/itemsPerPage/%d/page/%d", id + 1, PAGE, pg); j = get(p); arr = items_of(j); }
  else if (!strncmp(id, "d_", 2)) { /* the genre by its name in the list we gave */
    extra_get(ex, "genre", v, sizeof v); cJSON *cl = get(ar() ? "mainCategories?lang=ar" : "mainCategories?lang=en"), *x; const char *cat = NULL;
    if (cJSON_IsArray(cl)) cJSON_ArrayForEach(x, cl) if (!strcmp(s_(x, "title"), v) || (!*v && !cat)) cat = s_(x, "nb");
    if (cat) { snprintf(p, sizeof p, "videosByCategoryAndLanguage?category_id=%s&language_id=%s&videoKind=%d&orderby=desc&level=0&offset=%d", cat, id + 2, ser ? 2 : 1, skip); j = get(p); arr = items_of(j); }
    cJSON_Delete(cl); }
  else if (!strcmp(id, "search")) { if (skip) return metas_from(NULL); extra_get(ex, "search", v, sizeof v); char e[600]; enc(v, e, sizeof e); time_t now = time(NULL); struct tm tm; gmtime_r(&now, &tm);
    snprintf(p, sizeof p, "AdvancedSearch?level=0&videoTitle=%s&staffTitle=&year=1900,%d&page=0&type=%s", e, tm.tm_year + 1901, ser ? "series" : "movies"); j = get(p); arr = items_of(j); }
  else return NULL;
  if (!j) return NULL; cJSON *o = metas_from(arr); cJSON_Delete(j); return o;
}

/* the title's art from TMDB (Cinemana 2's way): its logo (the app's language, then English, then one without words; the
   most voted, PNG first) for the title drawn as a picture, and a full-size backdrop where Cinemana's own is a poster.
   Found by the IMDb id, else by the name and year */
static cJSON *tget(const char *path) { char url[1200], hdr[480]; if (!tmdb_call_any(path, url, sizeof url, hdr, sizeof hdr)) return NULL; size_t n; int st;
  unsigned char *b = net_fetch_sync_hdr(url, hdr[0] ? hdr : NULL, &n, &st, 12000); cJSON *j = b ? cJSON_Parse((const char *)b) : NULL; free(b); return j; }
static const char *best_art(const cJSON *list, const char *lang, int png) { const cJSON *x, *best = NULL; int bs = -1;
  cJSON_ArrayForEach(x, list) { const char *l = js_str(x, "iso_639_1", ""), *f = js_str(x, "file_path", ""); if (!*f) continue;
    int sc = (lang && !strcmp(l, lang) ? 3 : !strcmp(l, "en") ? 2 : !*l ? (png ? 1 : 3) : 0) * 1000 + (int)(js_num(x, "vote_average", 0) * 10) + (png && strstr(f, ".png") ? 500 : 0);
    if (sc >= 1000 && sc > bs) { bs = sc; best = x; } }
  return best ? js_str(best, "file_path", NULL) : NULL; }
/* the title's TMDB side, on a thread of its own while Cinemana's episode list comes (a page in about half the time):
   its id (by the IMDb id, else the name and year), logo and backdrop in one call, and for a series every season's
   episode names and pictures, the seasons asked side by side. Names TMDB has no Arabic for ("الحلقة 3") in English */
typedef struct { const cJSON *v; char logo[400], bd[400]; cJSON *eps; int tid, tv; } Art; /* tid: TMDB's id (for Trakt where there is no IMDb id) */ /* eps: {"s:e": {"n": name, "s": picture}} */
static int placeholder(const char *n) { return !n || !*n || !strncmp(n, "Episode ", 8) || !strncmp(n, "\xd8\xa7\xd9\x84\xd8\xad\xd9\x84\xd9\x82\xd8\xa9", 12); } /* (empty, "Episode N", "الحلقة N") */
static void *art_run(void *a) {
  Art *x = a; const cJSON *v = x->v; char tt[24], p[600], e[400]; int ser = is_series(v), tid = 0; const char *kind = ser ? "tv" : "movie"; imdb_of(v, tt, sizeof tt); cJSON *j;
  if (*tt) { snprintf(p, sizeof p, "/find/%s?external_source=imdb_id", tt); j = tget(p); const cJSON *r = cJSON_GetArrayItem(js_arr(j, ser ? "tv_results" : "movie_results"), 0);
    if (!r) { r = cJSON_GetArrayItem(js_arr(j, ser ? "movie_results" : "tv_results"), 0); if (r) kind = ser ? "movie" : "tv"; } tid = (int)js_num(r, "id", 0); cJSON_Delete(j); }
  if (!tid && *s_(v, "en_title")) { enc(s_(v, "en_title"), e, sizeof e); snprintf(p, sizeof p, "/search/%s?query=%s&%s=%s", kind, e, ser ? "first_air_date_year" : "year", s_(v, "year"));
    j = tget(p); tid = (int)js_num(cJSON_GetArrayItem(js_arr(j, "results"), 0), "id", 0); cJSON_Delete(j); }
  if (!tid) return NULL; x->tid = tid; x->tv = !strcmp(kind, "tv");
  /* one call: the pictures, and for a series seasons 1-19 with their episodes (TMDB's limit is 20 appended; a season that is not there is left out) */
  const char *lang = ar() ? "ar" : "en"; char ap[200] = "images"; int tv = !strcmp(kind, "tv"); if (tv) for (int i = 1; i <= 19; i++) { size_t l = strlen(ap); snprintf(ap + l, sizeof ap - l, ",season/%d", i); }
  snprintf(p, sizeof p, "/%s/%d?language=%s&append_to_response=%s&include_image_language=%s,en,null", kind, tid, lang, ap, lang); j = tget(p);
  const char *lg = best_art(js_arr(js_obj(j, "images"), "logos"), lang, 1), *bd = best_art(js_arr(js_obj(j, "images"), "backdrops"), NULL, 0);
  if (lg) snprintf(x->logo, sizeof x->logo, "https://image.tmdb.org/t/p/original%s", lg); if (bd) snprintf(x->bd, sizeof x->bd, "https://image.tmdb.org/t/p/original%s", bd);
  if (tv) { x->eps = cJSON_CreateObject(); int need = 0; cJSON *en = NULL;
    for (int pass = 0; pass < 2; pass++) { if (pass && (!need || !ar())) break; /* the English names, in one more call, only where Arabic ones are missing */
      if (pass) { snprintf(ap, sizeof ap, "season/1"); for (int i = 2; i <= 19; i++) { size_t l = strlen(ap); snprintf(ap + l, sizeof ap - l, ",season/%d", i); } snprintf(p, sizeof p, "/tv/%d?language=en&append_to_response=%s", tid, ap); en = tget(p); }
      for (int sn = 1; sn <= 19; sn++) { char sk[16]; snprintf(sk, sizeof sk, "season/%d", sn); const cJSON *ep;
        cJSON_ArrayForEach(ep, js_arr(cJSON_GetObjectItemCaseSensitive(pass ? en : j, sk), "episodes")) { char k[24], u[300]; snprintf(k, sizeof k, "%d:%d", sn, (int)js_num(ep, "episode_number", 0)); const char *nm = js_str(ep, "name", "");
          cJSON *o = cJSON_GetObjectItemCaseSensitive(x->eps, k);
          if (!o) { o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "n", nm); if (*js_str(ep, "still_path", "")) { snprintf(u, sizeof u, "https://image.tmdb.org/t/p/w780%s", js_str(ep, "still_path", "")); cJSON_AddStringToObject(o, "s", u); } cJSON_AddItemToObject(x->eps, k, o); if (placeholder(nm)) need = 1; }
          else if (pass && placeholder(js_str(o, "n", "")) && !placeholder(nm)) cJSON_ReplaceItemInObject(o, "n", cJSON_CreateString(nm)); } } }
    cJSON_Delete(en); }
  cJSON_Delete(j); return NULL; }
static cJSON *meta(const char *id) {
  char p[96]; snprintf(p, sizeof p, "allVideoInfo/id/%s", nb_of(id)); cJSON *v = get(p); if (!js_str(v, "nb", NULL)) { cJSON_Delete(v); return NULL; }
  const char *root = s_(v, "rootSeries"); if (*root && strcmp(root, "0") && strcmp(root, nb_of(id))) { snprintf(p, sizeof p, "allVideoInfo/id/%s", root); cJSON *r = get(p); if (js_str(r, "nb", NULL)) { cJSON_Delete(v); v = r; } else cJSON_Delete(r); }
  cJSON *m = meta_of(v, 1); Art art; memset(&art, 0, sizeof art); art.v = v; pthread_t at; int th = !pthread_create(&at, NULL, art_run, &art); if (!th) art_run(&art);
  cJSON *eps = NULL; if (is_series(v)) { snprintf(p, sizeof p, "videoSeason/id/%s", s_(v, "nb")); eps = get(p); } /* (meanwhile: Cinemana's episodes) */
  if (th) pthread_join(at, NULL);
  if (art.logo[0]) { cJSON_DeleteItemFromObject(m, "logo"); cJSON_AddStringToObject(m, "logo", art.logo); }
  { const char *cur = js_str(m, "background", ""); if (art.bd[0] && !strstr(cur, "metahub") && !strstr(cur, "cover")) { cJSON_DeleteItemFromObject(m, "background"); cJSON_AddStringToObject(m, "background", art.bd); } }
  if (art.tid && !*js_str(m, "imdb_id", "")) cJSON_AddNumberToObject(m, "tmdb_id", art.tid); /* (Trakt: the title by TMDB's id) */
  fprintf(stderr, "[cine] art from TMDB: %s%s, %d episode names\n", art.logo[0] ? "logo" : "no logo", art.bd[0] ? ", backdrop" : "", art.eps ? cJSON_GetArraySize(art.eps) : 0);
  if (is_series(v)) { cJSON *e, *vids = cJSON_AddArrayToObject(m, "videos");
    if (cJSON_IsArray(eps)) cJSON_ArrayForEach(e, eps) { cJSON *x = cJSON_CreateObject(); char vid[48], t[256], rel[40], k[24]; int ep = atoi(s_(e, "episodeNummer")), se = atoi(s_(e, "season"));
      snprintf(k, sizeof k, "%d:%d", se, ep); const cJSON *tm = cJSON_GetObjectItemCaseSensitive(art.eps, k); const char *nm = js_str(tm, "n", "");
      snprintf(vid, sizeof vid, "cine:%s", s_(e, "nb")); cJSON_AddStringToObject(x, "id", vid);
      if (!placeholder(nm)) snprintf(t, sizeof t, "%s", nm); else snprintf(t, sizeof t, ar() ? "الحلقة %d" : "Episode %d", ep); /* (TMDB's name for it, else its number) */
      cJSON_AddStringToObject(x, "title", t); cJSON_AddStringToObject(x, "name", t);
      cJSON_AddNumberToObject(x, "season", se); cJSON_AddNumberToObject(x, "episode", ep);
      if (*s_(e, "mDate")) { snprintf(rel, sizeof rel, "%.10sT00:00:00.000Z", s_(e, "mDate")); cJSON_AddStringToObject(x, "released", rel); }
      { char tb[1024]; const char *th2 = *js_str(tm, "s", "") ? js_str(tm, "s", "") : img(e, "imgObjUrl", tb, sizeof tb); if (*th2) cJSON_AddStringToObject(x, "thumbnail", th2); } /* (the episode's own picture where TMDB has one) */
      cJSON_AddItemToArray(vids, x); } }
  cJSON_Delete(eps); cJSON_Delete(art.eps); cJSON_Delete(v); cJSON *o = cJSON_CreateObject(); cJSON_AddItemToObject(o, "meta", m); return o;
}

static int res_of(const cJSON *f) { return atoi(s_(f, "resolution")); }
static int by_res(const void *a, const void *b) { return res_of(*(const cJSON *const *)b) - res_of(*(const cJSON *const *)a); }
static cJSON *streams(const char *id) { /* every quality, the best first */
  char p[96]; snprintf(p, sizeof p, "transcoddedFiles/id/%s", nb_of(id)); cJSON *j = get(p); if (!j) return NULL;
  cJSON *o = cJSON_CreateObject(), *ss = cJSON_AddArrayToObject(o, "streams"); const cJSON *f; const cJSON *list[16]; int n = 0;
  if (cJSON_IsArray(j)) cJSON_ArrayForEach(f, j) if (n < 16 && *s_(f, "videoUrl")) list[n++] = f;
  qsort(list, n, sizeof list[0], by_res);
  for (int i = 0; i < n; i++) { cJSON *s = cJSON_CreateObject(), *bh; char b[64]; cJSON_AddStringToObject(s, "name", "Cinemana"); snprintf(b, sizeof b, "%s", s_(list[i], "resolution")); cJSON_AddStringToObject(s, "title", b);
    cJSON_AddStringToObject(s, "url", s_(list[i], "videoUrl")); bh = cJSON_AddObjectToObject(s, "behaviorHints"); snprintf(b, sizeof b, "cine-%s", s_(list[i], "resolution")); cJSON_AddStringToObject(bh, "bingeGroup", b);
    cJSON_AddItemToArray(ss, s); }
  cJSON_Delete(j); return o;
}
/* ---- subtitles: Arabic only, from three sources the menu names (Cinemana's own, SubSource, OpenSubtitles) ---- */
typedef struct { char tt[24]; int series, season, ep; } VInfo;
static int vinfo(const char *nb, VInfo *o) { /* the video's IMDb id (an episode: its show's), season and episode */
  memset(o, 0, sizeof *o); char p[96]; snprintf(p, sizeof p, "allVideoInfo/id/%s", nb); cJSON *v = get(p); if (!js_str(v, "nb", NULL)) { cJSON_Delete(v); return 0; } /* shortcut: an episode Cinemana gives no info for (all of Revenge) has only its own subtitles */
  o->series = is_series(v); if (o->series) { o->season = atoi(s_(v, "season")); o->ep = atoi(s_(v, "episodeNummer")); }
  const char *root = s_(v, "rootSeries"); imdb_of(v, o->tt, sizeof o->tt);
  if (*root && strcmp(root, "0") && strcmp(root, nb)) { snprintf(p, sizeof p, "allVideoInfo/id/%s", root); cJSON *r = get(p); char t[24]; imdb_of(r, t, sizeof t); if (*t) snprintf(o->tt, sizeof o->tt, "%s", t); cJSON_Delete(r); }
  cJSON_Delete(v); return 1; }
static int ep_match(const char *name, int s, int e) { /* a file or release named for that episode: S01E02, 1x02, E02 */
  char l[400]; size_t i = 0; for (; name[i] && i < sizeof l - 1; i++) l[i] = (char)tolower((unsigned char)name[i]); l[i] = 0; char k[32];
  const char *f[] = { "s%02de%02d", "s%de%02d", "%dx%02d" }; for (int q = 0; q < 3; q++) { snprintf(k, sizeof k, f[q], s, e); const char *h = strstr(l, k); if (h && !isdigit((unsigned char)h[strlen(k)])) return 1; }
  snprintf(k, sizeof k, "e%02d", e); for (const char *h = strstr(l, k); h; h = strstr(h + 1, k)) if ((h == l || !isalpha((unsigned char)h[-1]) || h[-1] == 's' || isdigit((unsigned char)h[-1])) && !isdigit((unsigned char)h[strlen(k)])) return 1;
  return 0; }
static char ssKey[160];
static const char *ss_key(void) { return ssKey; }
void cine_keys_init(const char *dataDir) { /* main thread, at start: the SubSource key built in (then kept on this TV), else the kept one (the public releases have none) */
  for (int i = 0; i < SBK_SUBSOURCE_API_KEY_LEN && i + 1 < (int)sizeof ssKey; i++) ssKey[i] = (char)(SBK_SUBSOURCE_API_KEY[i] ^ SBK_SUBSOURCE_API_KEY_PAD[i % 32]);
  char p[1100]; snprintf(p, sizeof p, "%s/subsource.key", dataDir); FILE *f;
  if (ssKey[0]) { if ((f = fopen(p, "rb"))) fclose(f); else if ((f = fopen(p, "wb"))) { fputs(ssKey, f); fclose(f); } }
  else if ((f = fopen(p, "rb"))) { size_t n = fread(ssKey, 1, sizeof ssKey - 1, f); ssKey[n] = 0; fclose(f); while (n && (ssKey[n - 1] == '\n' || ssKey[n - 1] == ' ')) ssKey[--n] = 0; } }
static unsigned char *ss_raw(const char *path, size_t *n) { char url[600], h[260]; int st; snprintf(url, sizeof url, "https://api.subsource.net/api/v1%s", path); snprintf(h, sizeof h, "X-API-Key: %s", ss_key());
  unsigned char *b = net_fetch_sync_hdr(url, h, n, &st, 20000); if (!b) fprintf(stderr, "[cine] SubSource %.*s: %d\n", (int)strcspn(path + 1, "/?"), path + 1, st); return b; }
static cJSON *ss_get(const char *path) { size_t n; unsigned char *b = ss_raw(path, &n); cJSON *j = b ? cJSON_Parse((const char *)b) : NULL; free(b); return j; }
static void sub_add(cJSON *arr, const char *id, const char *url, const char *label) { cJSON *s = cJSON_CreateObject(); cJSON_AddStringToObject(s, "id", id); cJSON_AddStringToObject(s, "url", url); cJSON_AddStringToObject(s, "lang", "ara"); cJSON_AddStringToObject(s, "label", label); cJSON_AddItemToArray(arr, s); }
static void subsource(cJSON *arr, const VInfo *vi) {
  if (!*ss_key() || !*vi->tt) return; char p[200]; snprintf(p, sizeof p, "/movies/search?searchType=imdb&imdb=%s", vi->tt); cJSON *f = ss_get(p), *x; const cJSON *m = NULL;
  cJSON_ArrayForEach(x, js_arr(f, "data")) if (!m && (!vi->series || (int)js_numstr(x, "season", -1) == vi->season)) m = x;
  int mid = m ? (int)js_numstr(m, "movieId", 0) : 0; cJSON_Delete(f); if (!mid) return;
  snprintf(p, sizeof p, "/subtitles?movieId=%d&language=arabic&limit=50", mid); cJSON *l = ss_get(p); int k = 0;
  for (int pass = 0; pass < 2; pass++) cJSON_ArrayForEach(x, js_arr(l, "data")) { /* this episode's own first, season packs after */
    char rel[300] = "", lab[200], url[200], id[48]; const cJSON *r; cJSON_ArrayForEach(r, js_arr(x, "releaseInfo")) if (cJSON_IsString(r) && strlen(rel) + strlen(r->valuestring) + 2 < sizeof rel) { if (*rel) strcat(rel, " "); strcat(rel, r->valuestring); }
    int own = !vi->series || ep_match(rel, vi->season, vi->ep), pack = js_numstr(x, "files", 1) > 1, sid = (int)js_numstr(x, "subtitleId", 0);
    if (!sid || (vi->series && !own && !pack) || own != !pass || k >= 40) continue;
    const cJSON *r0 = cJSON_GetArrayItem(js_arr(x, "releaseInfo"), 0); snprintf(lab, sizeof lab, "%.150s", cJSON_IsString(r0) && *r0->valuestring ? r0->valuestring : "SubSource");
    if (vi->series) snprintf(url, sizeof url, CINE_BASE "/ss/%d.srt?s=%d&e=%d", sid, vi->season, vi->ep); else snprintf(url, sizeof url, CINE_BASE "/ss/%d.srt", sid);
    snprintf(id, sizeof id, "ss%d", sid); sub_add(arr, id, url, lab); k++; }
  cJSON_Delete(l); }
static unsigned u16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static unsigned char *unzip_pick(const unsigned char *z, size_t n, int s, int e, size_t *out) { /* a zip's subtitle: that episode's, else the biggest (every offset checked: the file is the internet's) */
  if (n < 22) return NULL; size_t eo = n - 22; while (eo > 0 && u32(z + eo) != 0x06054b50 && n - eo < 66000) eo--; if (u32(z + eo) != 0x06054b50) return NULL;
  size_t cd = u32(z + eo + 16), cnt = u16(z + eo + 10), best = 0, bsz = 0; int bmatch = 0, found = 0;
  for (size_t i = 0, o = cd; i < cnt && o + 46 <= n && u32(z + o) == 0x02014b50; i++) {
    size_t nl = u16(z + o + 28), xl = u16(z + o + 30), cl = u16(z + o + 32); if (o + 46 + nl > n) break; char nm[300]; size_t k = nl < sizeof nm - 1 ? nl : sizeof nm - 1; memcpy(nm, z + o + 46, k); nm[k] = 0;
    size_t L = strlen(nm); int sub = L > 4 && (!strcasecmp(nm + L - 4, ".srt") || !strcasecmp(nm + L - 4, ".vtt")); int mt = s > 0 && ep_match(strrchr(nm, '/') ? strrchr(nm, '/') + 1 : nm, s, e); size_t sz = u32(z + o + 24);
    if (sub && (!found || mt > bmatch || (mt == bmatch && sz > bsz))) { found = 1; best = o; bsz = sz; bmatch = mt; }
    o += 46 + nl + xl + cl; }
  if (!found || (s > 0 && !bmatch && cnt > 1)) return NULL; /* a pack without this episode */
  unsigned meth = u16(z + best + 10); size_t csz = u32(z + best + 20), usz = u32(z + best + 24), lo = u32(z + best + 42);
  if (lo + 30 > n || u32(z + lo) != 0x04034b50 || usz > 8u << 20) return NULL; size_t d = lo + 30 + u16(z + lo + 26) + u16(z + lo + 28); if (d + csz > n) return NULL;
  unsigned char *b = malloc(usz + 1); if (!b) return NULL;
  if (meth == 0 && csz == usz) memcpy(b, z + d, usz);
  else if (meth == 8) { z_stream zs; memset(&zs, 0, sizeof zs); if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) { free(b); return NULL; } zs.next_in = (unsigned char *)z + d; zs.avail_in = (uInt)csz; zs.next_out = b; zs.avail_out = (uInt)usz;
    int rc = inflate(&zs, Z_FINISH); size_t got = usz - zs.avail_out; inflateEnd(&zs); if (rc != Z_STREAM_END && !got) { free(b); return NULL; } usz = got; }
  else { free(b); return NULL; }
  b[usz] = 0; *out = usz; return b; }
static unsigned char *ss_file(const char *sid, int s, int e, size_t *len) {
  char p[96]; snprintf(p, sizeof p, "/subtitles/%d/download", atoi(sid)); size_t n; unsigned char *b = ss_raw(p, &n); if (!b) return NULL;
  if (n > 4 && b[0] == 'P' && b[1] == 'K') { unsigned char *f = unzip_pick(b, n, s, e, len); free(b); if (!f) fprintf(stderr, "[cine] SubSource %s: no subtitle for it in the zip\n", sid); return f; }
  *len = n; return b; }
static cJSON *subtitles(const char *id) { /* the addon's list: Cinemana's own Arabic files, then SubSource's */
  char p[96]; snprintf(p, sizeof p, "translationFiles/id/%s", nb_of(id)); cJSON *j = get(p);
  cJSON *o = cJSON_CreateObject(), *ss = cJSON_AddArrayToObject(o, "subtitles"); const cJSON *t; int k = 0;
  cJSON_ArrayForEach(t, js_arr(j, "translations")) { const char *u = s_(t, "file"); if (strncmp(u, "http", 4) || strcmp(s_(t, "extention"), "srt") || strcmp(s_(t, "type"), "ar")) continue;
    char sid[32]; snprintf(sid, sizeof sid, "cine-%d", k++); sub_add(ss, sid, u, "Cinemana"); }
  cJSON_Delete(j); VInfo vi; if (vinfo(nb_of(id), &vi)) subsource(ss, &vi); return o;
}
static cJSON *os_subs(const char *type, const char *id) { /* OpenSubtitles' Arabic ones (the list core/subs.c asks for) */
  VInfo vi; cJSON *o = cJSON_CreateObject(), *ss = cJSON_AddArrayToObject(o, "subtitles"); if (!vinfo(nb_of(id), &vi) || !*vi.tt) return o; (void)type;
  char p[300], vid[64]; if (vi.series) snprintf(vid, sizeof vid, "%s:%d:%d", vi.tt, vi.season, vi.ep); else snprintf(vid, sizeof vid, "%s", vi.tt);
  snprintf(p, sizeof p, "https://opensubtitles-v3.strem.io/subtitles/%s/%s.json", vi.series ? "series" : "movie", vid); size_t n; int st; unsigned char *b = net_fetch_sync(p, &n, &st, 20000);
  cJSON *j = b ? cJSON_Parse((const char *)b) : NULL; free(b); const cJSON *x;
  cJSON_ArrayForEach(x, js_arr(j, "subtitles")) if (!strcmp(js_str(x, "lang", ""), "ara") && *js_str(x, "url", "")) sub_add(ss, js_str(x, "id", "os"), js_str(x, "url", ""), "OpenSubtitles");
  cJSON_Delete(j); return o; }

unsigned char *cine_answer(const char *url, size_t *len, int *status) {
  *len = 0; *status = 0; cJSON *o = NULL; const char *p = url + strlen(CINE_BASE);
  if (strncmp(url, CINE_BASE "/", strlen(CINE_BASE) + 1)) { *status = 404; return NULL; }
  if (!strncmp(p, "/manifest.json", 14)) o = manifest();
  else if (!strncmp(p, "/library.json", 13)) { /* the account's Favorites (kind 3): the Library */
    char q[32] = "", pv[8] = ""; if (strchr(p, '?')) snprintf(q, sizeof q, "%s", strchr(p, '?') + 1); extra_get(q, "pages", pv, sizeof pv);
    if (signed_in()) { cJSON *j = uget_all(3, 0, *pv ? atoi(pv) : 600); o = metas_from(j); cJSON_Delete(j); } } /* (every page, or the newest few: ?pages=N) */
  else if (!strncmp(p, "/ss/", 4)) { /* /ss/<id>.srt[?s=S&e=E]: a SubSource file (its key on the download; a season's zip opened here) */
    char q[64] = "", sv[8], ev[8]; if (strchr(p, '?')) snprintf(q, sizeof q, "%s", strchr(p, '?') + 1); extra_get(q, "s", sv, sizeof sv); extra_get(q, "e", ev, sizeof ev);
    unsigned char *f = ss_file(p + 4, atoi(sv), atoi(ev), len); if (f) { *status = 200; return f; } *status = 404; return NULL; }
  else if (!strncmp(p, "/ossubs/", 8)) { char ty[16] = "", vid[200] = "", d[200]; sscanf(p + 8, "%15[^/]/%199[^.]", ty, vid); dec(vid, d, sizeof d); o = os_subs(ty, d); }
  else if (!strncmp(p, "/history.json", 13)) { /* the account's Watch History (kind 1), every page or the newest ?pages=N: the Library's In progress */
    char q[32] = "", pv[8] = ""; if (strchr(p, '?')) snprintf(q, sizeof q, "%s", strchr(p, '?') + 1); extra_get(q, "pages", pv, sizeof pv);
    if (signed_in()) { cJSON *j = uget_all(1, 0, *pv ? atoi(pv) : 600); o = metas_from(j); cJSON_Delete(j); } }
  else if (!strncmp(p, "/skips/", 7)) { /* /skips/<nb>.json: Cinemana's own intro and credits marks, as the player's skip sources answer ({"found", "intro", "outro"}) */
    char nb[32]; snprintf(nb, sizeof nb, "%.*s", (int)strcspn(p + 7, ".?"), p + 7); char q[96]; snprintf(q, sizeof q, "allVideoInfo/id/%s", nb); cJSON *v = get(q);
    double dur = js_numstr(v, "duration", 0), is = -1, ie = 0, os = -1, oe = 0; const cJSON *sk = js_arr(v, "introSkipping"), *x;
    cJSON_ArrayForEach(x, sk) { double a = js_numstr(x, "start", -1), b = js_numstr(x, "end", -1); if (a < 0 || b <= a) continue;
      if (is < 0 && (!dur || a < dur * 0.5)) { is = a; ie = b; } else if (os < 0 && dur && a > dur * 0.6) { os = a; oe = b; } }
    o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "found", is >= 0 || os >= 0);
    if (is >= 0) { cJSON *a = cJSON_AddObjectToObject(o, "intro"); cJSON_AddNumberToObject(a, "start_sec", is); cJSON_AddNumberToObject(a, "end_sec", ie); }
    if (os >= 0) { cJSON *a = cJSON_AddObjectToObject(o, "outro"); cJSON_AddNumberToObject(a, "start_sec", os); cJSON_AddNumberToObject(a, "end_sec", oe); }
    cJSON_Delete(v); }
  else if (!strncmp(p, "/notifs.json", 12)) { /* the account's notifications (new episodes of the series it follows): read only, never marked read */
    cJSON *j = signed_in() ? uget("get_notifications", "count=30") : NULL; const cJSON *x;
    if (j) { o = cJSON_CreateObject(); cJSON *l = cJSON_AddArrayToObject(o, "items");
      cJSON_ArrayForEach(x, js_arr(j, "notifications")) { cJSON *it = cJSON_CreateObject(); cJSON *mm = meta_of(x, 0);
        cJSON_AddStringToObject(it, "id", s_(x, "id")); cJSON_AddStringToObject(it, "show", js_str(mm, "id", "")); cJSON_AddStringToObject(it, "name", js_str(mm, "name", ""));
        cJSON_AddNumberToObject(it, "season", atoi(s_(x, "season"))); cJSON_AddNumberToObject(it, "episode", atoi(s_(x, "episodeNummer"))); cJSON_Delete(mm); cJSON_AddItemToArray(l, it); }
      cJSON_Delete(j); } }
  else if (!strncmp(p, "/user/", 6)) { /* /user/add|remove?kind=K&id=NB: one change to the account's lists */
    char kind[8], nb[32], q[200], form[96]; snprintf(q, sizeof q, "%s", strchr(p, '?') ? strchr(p, '?') + 1 : ""); extra_get(q, "kind", kind, sizeof kind); extra_get(q, "id", nb, sizeof nb);
    snprintf(form, sizeof form, "kind=%s&videoId=%s", kind, nb_of(nb)); cJSON *j = *kind && *nb ? uget(!strncmp(p + 6, "add", 3) ? "addToHistory" : "removeFromHistory", form) : NULL;
    if (j) { cJSON_Delete(j); o = cJSON_CreateObject(); } }
  else { /* /<resource>/<type>/<id>[/<extra>].json */
    char res[16] = "", type[16] = "", rid[200] = "", ex[700] = "", id[200]; const char *q = p + 1; char part[4][700]; int np = 0;
    while (*q && np < 4) { size_t l = strcspn(q, "/?"); if (l >= sizeof part[0]) l = sizeof part[0] - 1; memcpy(part[np], q, l); part[np][l] = 0; np++; q += l; if (*q != '/') break; q++; }
    if (np >= 3) { char *dot = strstr(part[np - 1], ".json"); if (dot) *dot = 0;
      snprintf(res, sizeof res, "%s", part[0]); snprintf(type, sizeof type, "%s", part[1]); snprintf(rid, sizeof rid, "%s", part[2]); if (np == 4) snprintf(ex, sizeof ex, "%s", part[3]);
      dec(rid, id, sizeof id);
      if (!strcmp(res, "catalog")) o = catalog(type, id, ex); else if (!strcmp(res, "meta")) o = meta(id);
      else if (!strcmp(res, "stream")) o = streams(id); else if (!strcmp(res, "subtitles")) o = subtitles(id); }
  }
  if (!o) { *status = 0; return NULL; }
  char *t = cJSON_PrintUnformatted(o); cJSON_Delete(o); if (!t) return NULL; *len = strlen(t); *status = 200; return (unsigned char *)t;
}
