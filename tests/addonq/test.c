/* #107: an addon address with a query after /manifest.json: the base stays without it, every request ends with it */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "core/addons.c"
int sb_addon_on(const cJSON *a) { (void)a; return 1; }
cJSON *sb_addons(void) { return NULL; }
static int n;
static void check(const char *transport, const char *res, const char *type, const char *id, const char *extra, const char *want) {
  cJSON *ad = cJSON_CreateObject(); cJSON_AddStringToObject(ad, "transportUrl", transport);
  char base[SB_ADDON_BASE], q[SB_ADDON_Q], url[SB_ADDON_REQ]; addon_base(ad, base, sizeof base); addon_query(ad, q, sizeof q);
  addon_url(url, sizeof url, base, res, type, id, extra); addon_q_add(url, sizeof url, q);
  if (strcmp(url, want)) { fprintf(stderr, "FAIL %s\n  got  %s\n  want %s\n", transport, url, want); assert(0); }
  cJSON_Delete(ad); n++; }
int main(void) {
  /* no query: exactly as before */
  check("https://h.test/x/manifest.json", "stream", "movie", "tt1", NULL, "https://h.test/x/stream/movie/tt1.json");
  check("https://h.test/manifest.json", "meta", "series", "tt2", NULL, "https://h.test/meta/series/tt2.json");
  check("https://h.test/x/manifest.json?", "stream", "movie", "tt1", NULL, "https://h.test/x/stream/movie/tt1.json");
  check("https://h.test/x/", "stream", "movie", "tt1", NULL, "https://h.test/x/stream/movie/tt1.json");
  /* a query: after the request's path */
  check("https://h.test/x/manifest.json?token=abc", "stream", "movie", "tt1", NULL, "https://h.test/x/stream/movie/tt1.json?token=abc");
  check("https://h.test/x/manifest.json?token=abc&lang=fr", "subtitles", "series", "tt2:1:3", "videoSize=5", "https://h.test/x/subtitles/series/tt2%3A1%3A3/videoSize=5.json?token=abc&lang=fr");
  check("https://h.test/manifest.json?k=a/b+c", "catalog", "movie", "top", "skip=100", "https://h.test/catalog/movie/top/skip=100.json?k=a/b+c");
  /* a long setup in the path and a query */
  { char t[2000], w[2400]; char cfg[1501]; memset(cfg, 'c', 1500); cfg[1500] = 0;
    snprintf(t, sizeof t, "https://h.test/%s/manifest.json?key=zz", cfg); snprintf(w, sizeof w, "https://h.test/%s/stream/movie/tt1.json?key=zz", cfg); check(t, "stream", "movie", "tt1", NULL, w); }
  /* a query longer than its room: left out (as before), never cut */
  { char t[1200], q[700]; memset(q, 'q', 699); q[0] = '?'; q[699] = 0; snprintf(t, sizeof t, "https://h.test/x/manifest.json%s", q); check(t, "stream", "movie", "tt1", NULL, "https://h.test/x/stream/movie/tt1.json"); }
  /* a raw space, quotes, braces or an accent in the address go out percent-encoded, as the official core sends them; %XX stays */
  check("https://h.test/{\"a\":1 b}/manifest.json?q=\u00e9", "stream", "movie", "tt1", NULL, "https://h.test/%7B%22a%22:1%20b%7D/stream/movie/tt1.json?q=%C3%A9");
  check("https://h\u00e9.test/x y/manifest.json", "stream", "movie", "tt1", NULL, "https://h\u00e9.test/x%20y/stream/movie/tt1.json"); /* (the host as it is: only the path is encoded) */
  check("https://h.test/%7Bx%7D/manifest.json", "stream", "movie", "tt1", NULL, "https://h.test/%7Bx%7D/stream/movie/tt1.json");
  /* addon_base never carries the query */
  { cJSON *ad = cJSON_CreateObject(); cJSON_AddStringToObject(ad, "transportUrl", "https://h.test/x/manifest.json?token=abc"); char b[256]; addon_base(ad, b, sizeof b); assert(!strcmp(b, "https://h.test/x")); cJSON_Delete(ad); n++; }
  fprintf(stderr, "addonq: %d cases passed\n", n); return 0; }
