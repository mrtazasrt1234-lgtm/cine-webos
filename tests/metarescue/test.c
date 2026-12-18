/* stubs for what the metadata section of stremio.c calls; each request waits until a case answers it */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/json.h"
#define SB_ID 256
#define SB_ADDON_BASE 512
#define SB_ADDON_REQ 1536
#define CINEMETA "https://cinemeta.test"
#define SB_ADDON_Q 512
#include <ctype.h>
#include <stdint.h>
typedef uint32_t Uint32; static Uint32 SDL_GetTicks(void) { return 0; } /* (the meta code's log lines: their times are not what is tested) */
typedef void (*NetCb)(int, const unsigned char *, size_t, void *);
typedef struct { int maxAge; } AddonCache;
enum { ADDON = 1, TMDB, CINE, DISK };
typedef struct { int kind, used, first; unsigned id; NetCb cb; void *ud; char url[600]; } Pending;
static Pending pend[64]; static int np; static unsigned nextId = 1;
static int runMs = -1, key = 1, diskOk, diskWrites, calls; static cJSON *addons, *got; static char disk[8192];
static unsigned enq(int kind, int first, const char *url, NetCb cb, void *ud) { assert(np < 64); pend[np] = (Pending){ kind, 0, first, nextId++, cb, ud, "" }; snprintf(pend[np].url, sizeof pend[np].url, "%s", url); return pend[np++].id; }
static int kind_of(const char *url) { return strstr(url, "cinemeta.test") ? CINE : ADDON; }
static unsigned net_get(const char *url, NetCb cb, void *ud) { return enq(kind_of(url), 0, url, cb, ud); }
static unsigned net_get_first(const char *url, NetCb cb, void *ud) { assert(kind_of(url) == CINE); return enq(CINE, 1, url, cb, ud); }
static unsigned net_file(const char *path, NetCb cb, void *ud) { return enq(DISK, 0, path, cb, ud); }
static int net_running_ms(unsigned id) { for (int i = np - 1; i >= 0; i--) if (pend[i].id == id) return pend[i].used ? -1 : runMs; return -1; }
static cJSON *net_json(const unsigned char *b) { return b ? cJSON_Parse((const char *)b) : NULL; }
static void net_json_free(cJSON *j) { cJSON_Delete(j); }
static unsigned addon_gen(void) { return 7; }
static cJSON *sb_addons(void) { return addons; }
static int addon_serves(const cJSON *a, const char *res, const char *type, const char *id) { const char *u = js_str(a, "transportUrl", ""); return strstr(u, "cinemeta") ? !strncmp(id, "tt", 2) : 1; }
static void addon_base(const cJSON *a, char *out, size_t cap) { snprintf(out, cap, "%s", js_str(a, "transportUrl", "")); }
static void addon_url(char *out, size_t cap, const char *base, const char *res, const char *type, const char *id, const char *extra) { snprintf(out, cap, "%s/%s/%s/%s.json", base, res, type, id); }
static void addon_query(const cJSON *a, char *out, size_t cap) { const char *u = js_str(a, "transportUrl", ""), *q = strchr(u, '?'); snprintf(out, cap, "%s", q ? q : ""); }
static void addon_q_add(char *url, size_t cap, const char *q) { size_t n = strlen(url); if (q && *q && n < cap) snprintf(url + n, cap - n, "%s", q); }
static int cache_file(const char *k, int age, char *path, size_t cap) { snprintf(path, cap, "disk"); return diskOk; }
static void cache_write(const char *k, const void *b, size_t n) { assert(n < sizeof disk); memcpy(disk, b, n); disk[n] = 0; diskWrites++; }
static void addon_cache_hints(const cJSON *j, AddonCache *h) { h->maxAge = (int)js_num(j, "cacheMaxAge", 0); }
static int sb_is_imdb(const char *id) { return id && id[0] == 't' && id[1] == 't'; }
static void copy_str(char *out, size_t cap, const char *s) { snprintf(out, cap, "%s", s); }
static int live; static void *rec[64]; /* request records alive */
static void *t_calloc(size_t n, size_t s) { void *p = calloc(n, s); rec[live++] = p; return p; }
static void t_free(void *p) { for (int i = 0; i < live; i++) if (rec[i] == p) { rec[i] = rec[--live]; break; } free(p); }
#define calloc t_calloc
#define free t_free
#include "meta-section.inc"
#undef calloc
#undef free

static void answer(cJSON *m, void *ud) { calls++; got = m; }
static void reply(int kind, int st, const char *body) {
  for (int i = 0; i < np; i++) if (!pend[i].used && pend[i].kind == kind) { pend[i].used = 1; pend[i].cb(st, (const unsigned char *)body, body ? strlen(body) : 0, pend[i].ud); return; }
  fprintf(stderr, "no request of kind %d waiting\n", kind); abort(); }
static int waiting(int kind) { int n = 0; for (int i = 0; i < np; i++) if (!pend[i].used && pend[i].kind == kind) n++; return n; }
static int asked(int kind) { int n = 0; for (int i = 0; i < np; i++) if (pend[i].kind == kind) n++; return n; }
static void reset(const char *addonJson) {
  assert(live == 0); for (int i = 0; i < 16; i++) assert(!metaWatch[i]);
  for (int i = 0; i < np; i++) assert(pend[i].used);
  for (int i = 0; i < 40; i++) { cJSON_Delete(metaMem[i].meta); memset(&metaMem[i], 0, sizeof metaMem[i]); }
  cJSON_Delete(addons); addons = cJSON_Parse(addonJson); np = calls = diskOk = diskWrites = 0; runMs = -1; key = 1; got = NULL; disk[0] = 0; }
#define ONE "[{\"transportUrl\":\"https://addon.test\"}]"
#define WITH_CINE "[{\"transportUrl\":\"https://addon.test\"},{\"transportUrl\":\"https://cinemeta.test\"}]"
static const char *A_SER = "{\"meta\":{\"id\":\"tt0000001\",\"name\":\"Addon's\",\"videos\":[{\"id\":\"tt0000001:1:1\"}]}}";
static const char *A_EMPTY = "{\"meta\":{\"id\":\"tt0000001\",\"name\":\"Addon's\",\"videos\":[]}}";
static const char *C_SER = "{\"meta\":{\"id\":\"tt0000001\",\"name\":\"Cinemeta's\",\"videos\":[{\"id\":\"tt0000001:1:1\"}]}}";
static const char *name(void) { return js_str(got, "name", ""); }
static void ser(const char *id) { sb_meta("series", id, answer, NULL); }
static int cases;
#define CASE(s) (cases++, fprintf(stderr, "  %s\n", s))
int main(void) {
  addons = cJSON_Parse("[]");
  CASE("working addon: its page, Cinemeta never asked");
  reset(ONE); ser("tt0000001"); runMs = 300; sb_meta_tick(); reply(ADDON, 200, A_SER);
  assert(calls == 1 && !strcmp(name(), "Addon's") && !asked(CINE) && diskWrites == 1);
  CASE("addon on it 4.9 s: still waited for");
  reset(ONE); ser("tt0000001"); runMs = 4900; sb_meta_tick(); assert(!asked(CINE)); reply(ADDON, 200, A_SER); assert(calls == 1 && !strcmp(name(), "Addon's"));
  CASE("addon still queued (no worker yet): no rescue, however long");
  reset(ONE); ser("tt0000001"); runMs = -1; for (int i = 0; i < 100; i++) sb_meta_tick(); assert(!asked(CINE)); reply(ADDON, 200, A_SER); assert(calls == 1);
  CASE("addon stuck 5 s: Cinemeta's page; the addon's late answer kept on disk only");
  reset(ONE); ser("tt0000001"); runMs = 5000; sb_meta_tick(); sb_meta_tick(); assert(asked(CINE) == 1 && pend[1].first);
  reply(CINE, 200, C_SER); assert(calls == 1 && !strcmp(name(), "Cinemeta's") && diskWrites == 0);
  reply(ADDON, 200, A_SER); assert(calls == 1 && !strcmp(name(), "Cinemeta's") && diskWrites == 1 && strstr(disk, "Addon's"));
  assert(!strcmp(js_str(sb_meta_cached("series", "tt0000001"), "name", ""), "Cinemeta's"));
  CASE("addon stuck, then answers before Cinemeta: the addon's");
  reset(ONE); ser("tt0000001"); runMs = 6000; sb_meta_tick(); reply(ADDON, 200, A_SER); assert(calls == 1 && !strcmp(name(), "Addon's")); reply(CINE, 200, C_SER); assert(calls == 1 && !strcmp(name(), "Addon's"));
  CASE("addon stuck, Cinemeta's page, then the addon fails: Cinemeta's kept on disk (as on main)");
  reset(ONE); ser("tt0000001"); runMs = 6000; sb_meta_tick(); reply(CINE, 200, C_SER); assert(calls == 1 && diskWrites == 0); reply(ADDON, 504, "{}"); assert(calls == 1 && diskWrites == 1 && strstr(disk, "Cinemeta's"));
  CASE("eight addons, no Cinemeta in the list: never asked (as on main)");
  reset("[{\"transportUrl\":\"https://a1.test\"},{\"transportUrl\":\"https://a2.test\"},{\"transportUrl\":\"https://a3.test\"},{\"transportUrl\":\"https://a4.test\"},{\"transportUrl\":\"https://a5.test\"},{\"transportUrl\":\"https://a6.test\"},{\"transportUrl\":\"https://a7.test\"},{\"transportUrl\":\"https://a8.test\"}]");
  ser("tt0000001"); runMs = 9000; sb_meta_tick(); assert(!asked(CINE)); for (int i = 0; i < 8; i++) reply(ADDON, 504, "{}"); assert(calls == 1 && !got && !asked(CINE));
  CASE("addon stuck then fails, Cinemeta fails too: nothing (once), Cinemeta not asked twice");
  reset(ONE); ser("tt0000001"); runMs = 6000; sb_meta_tick(); reply(ADDON, 504, "{}"); assert(!calls); reply(CINE, 0, NULL); assert(calls == 1 && !got && asked(CINE) == 1);
  CASE("addon fails at once: Cinemeta next, as before");
  reset(ONE); ser("tt0000001"); reply(ADDON, 504, "{}"); assert(asked(CINE) == 1 && !pend[1].first); reply(CINE, 200, C_SER); assert(calls == 1 && !strcmp(name(), "Cinemeta's") && diskWrites == 1);
  CASE("Cinemeta in the addon list: asked in its place, never rescued against itself");
  reset(WITH_CINE); ser("tt0000001"); reply(ADDON, 504, "{}"); runMs = 9000; sb_meta_tick(); assert(asked(CINE) == 1); reply(CINE, 200, C_SER); assert(calls == 1);
  CASE("Cinemeta first in the list, slow: no second Cinemeta");
  reset("[{\"transportUrl\":\"https://cinemeta.test\"},{\"transportUrl\":\"https://addon.test\"}]"); ser("tt0000001"); runMs = 9000; sb_meta_tick(); assert(asked(CINE) == 1); reply(CINE, 200, C_SER); assert(calls == 1);
  CASE("a movie needs no episodes");
  reset(ONE); sb_meta("movie", "tt0000002", answer, NULL); reply(ADDON, 200, "{\"meta\":{\"id\":\"tt0000002\",\"name\":\"Addon's\"}}"); assert(calls == 1 && !asked(CINE));
  CASE("a movie's addon stuck: Cinemeta's");
  reset(ONE); sb_meta("movie", "tt0000002", answer, NULL); runMs = 7000; sb_meta_tick(); reply(CINE, 200, "{\"meta\":{\"id\":\"tt0000002\",\"name\":\"Cinemeta's\"}}"); assert(calls == 1 && !strcmp(name(), "Cinemeta's")); reply(ADDON, 0, NULL);
  CASE("a tmdb: id stuck: as before (no rescue, no TMDB, no Cinemeta)");
  reset(ONE); ser("tmdb:123"); runMs = 9000; sb_meta_tick(); assert(!asked(CINE) && !asked(TMDB)); reply(ADDON, 504, "{}"); assert(calls == 1 && !got);
  CASE("a series with no episodes from the addon: its page, as before");
  reset(ONE); ser("tt0000001"); reply(ADDON, 200, A_EMPTY); assert(calls == 1 && !strcmp(name(), "Addon's") && !asked(CINE));
  CASE("Cinemeta's rescue taken as main takes Cinemeta's last answer (whatever its id); the addon's late one on disk");
  reset(ONE); ser("tt0000001"); runMs = 6000; sb_meta_tick(); reply(CINE, 200, "{\"meta\":{\"id\":\"tt9999999\",\"name\":\"Cinemeta's\",\"videos\":[{}]}}"); assert(calls == 1); reply(ADDON, 200, A_SER); assert(calls == 1 && strstr(disk, "Addon's"));
  CASE("an id that is neither: as before");
  reset(ONE); ser("kitsu:1"); runMs = 9000; sb_meta_tick(); reply(ADDON, 504, "{}"); assert(calls == 1 && !got && !asked(TMDB) && !asked(CINE));
  reset(ONE); sb_meta("channel", "tt0000003", answer, NULL); runMs = 9000; sb_meta_tick(); assert(!asked(CINE)); reply(ADDON, 0, NULL); assert(calls == 1 && !asked(CINE));
  CASE("a disk copy: shown at once, refreshed, never rescued");
  reset(ONE); diskOk = 1; ser("tt0000001"); reply(DISK, 200, A_SER); assert(calls == 1); runMs = 9000; sb_meta_tick(); assert(!asked(CINE)); reply(ADDON, 200, A_SER); assert(calls == 1 && diskWrites == 1);
  CASE("a disk copy younger than the addon's cacheMaxAge: no request");
  reset(ONE); diskOk = 1; ser("tt0000001"); reply(DISK, 200, "{\"cacheMaxAge\":3600,\"meta\":{\"id\":\"tt0000001\",\"videos\":[{}]}}"); assert(calls == 1 && np == 1);
  CASE("an addon with a query after its address: the meta request carries it (#107)");
  reset("[{\"transportUrl\":\"https://addon.test?token=abc\"}]"); ser("tt0000001"); assert(strstr(pend[0].url, "/meta/series/tt0000001.json?token=abc")); runMs = 6000; sb_meta_tick(); assert(!strchr(pend[1].url, '?')); reply(ADDON, 200, A_SER); reply(CINE, 200, C_SER); assert(calls == 1);
  CASE("two pages asking at once: each answered once");
  reset(ONE); ser("tt0000001"); ser("tt0000001"); runMs = 6000; sb_meta_tick(); assert(asked(CINE) == 2); reply(CINE, 200, C_SER); reply(CINE, 200, C_SER); reply(ADDON, 504, "{}"); reply(ADDON, 504, "{}"); assert(calls == 2);
  reset("[]"); cJSON_Delete(addons);
  fprintf(stderr, "metarescue: %d cases passed\n", cases); return 0;
}
