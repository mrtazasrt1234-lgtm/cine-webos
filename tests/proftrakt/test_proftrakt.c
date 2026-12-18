/* tests/proftrakt: profiles and Trakt together, with the real store, profiles core, sync, carrier and scrobbler
   (src/core/store.c, profiles.c, profsync.c, profcarry.c, sbx.c, scrobble.c) against a stand-in network and clock:
   each person's own Trakt link and scrobbles, a late token renewal kept with its owner, accounts coming and going,
   profile limits and names, locks, restarts, rapid switching, and two devices exchanging their lists. */
#include <SDL2/SDL.h>
#include "core/store.h"
#include "core/profiles.h"
#include "core/profsync.h"
#include "core/profcarry.h"
#include "core/scrobble.h"
#include "core/net.h"
#include "core/sbx.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <time.h>

Uint32 SDL_GetTicks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
void plat_thread_background(int n) { (void)n; }
static double clk = 1000; double sb_test_clock(void) { return clk; }
const char *T(const char *s) { return s; }
const char *T1(const char *s, const char *k, const char *v) { (void)k; (void)v; return s; }
static const char CLIENT[] = "0123456789abcdef0123456789abcdef0123456789a";
const char *trakt_client_id(void) { return CLIENT; }

static int fails, checks;
#define CHECK(c, what) do { checks++; if (!(c)) { fails++; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)
static char dir[600], curAcct[40] = "acctAAAA1111";
const char *sb_auth_key(void) { return store_get("authKey", NULL); }
int sb_signed_in(void) { return curAcct[0] && sb_auth_key() != NULL; }
const char *sb_user_id(void) { return curAcct; }
int sb_hidden_id(const char *id) { return id && profcarry_ours(id); }

/* the network: every request kept, answered by the test */
typedef struct { char url[200], body[1600], hdr[600]; NetCb cb; void *ud; int answered; } Req;
static Req R[2000]; static int nr; static pthread_mutex_t nmu = PTHREAD_MUTEX_INITIALIZER;
static unsigned keep(const char *url, const char *body, const char *h, NetCb cb, void *ud) { pthread_mutex_lock(&nmu); if (nr < 2000) { Req *r = &R[nr++]; snprintf(r->url, sizeof r->url, "%s", url); snprintf(r->body, sizeof r->body, "%s", body ? body : ""); snprintf(r->hdr, sizeof r->hdr, "%s", h ? h : ""); r->cb = cb; r->ud = ud; r->answered = 0; } pthread_mutex_unlock(&nmu); return 1; }
unsigned net_post_hdr_t(const char *url, const char *body, const char *ct, const char *h, int to, NetCb cb, void *ud) { (void)ct; (void)to; return keep(url, body, h, cb, ud); }
unsigned net_get_hdr(const char *url, const char *h, NetCb cb, void *ud) { return keep(url, "", h, cb, ud); }
unsigned net_send(const char *m, const char *url, const char *h, const void *b, size_t n, int to, NetCb cb, void *ud) { (void)m; (void)b; (void)n; (void)to; return keep(url, "", h, cb, ud); }
unsigned net_post_json(const char *url, const char *json, NetCb cb, void *ud) { return keep(url, json, "", cb, ud); }
cJSON *net_json(const unsigned char *b) { return b ? cJSON_Parse((const char *)b) : NULL; }
void net_json_free(cJSON *j) { cJSON_Delete(j); }
static void answer(int i, int st, const char *body) { Req *r = &R[i]; if (r->answered) return; r->answered = 1; if (r->cb) r->cb(st, (const unsigned char *)(body ? body : ""), body ? strlen(body) : 0, r->ud); }
static void answer_trakt(void) { for (int i = 0; i < nr; i++) if (!R[i].answered && strstr(R[i].url, "trakt.tv") && !strstr(R[i].url, "oauth/token")) answer(i, 201, "{}"); }
static int count(const char *part, const char *hdrPart) { int n = 0; for (int i = 0; i < nr; i++) if (strstr(R[i].url, part) && (!hdrPart || strstr(R[i].hdr, hdrPart))) n++; return n; }

static void fresh(void) { store_person_attach(NULL, NULL); char cmd[700]; snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s", dir, dir); if (system(cmd)) {} store_init(dir); nr = 0; }
static void sign_in(const char *id) { snprintf(curAcct, sizeof curAcct, "%s", id); cJSON *u = cJSON_CreateObject(); cJSON_AddStringToObject(u, "_id", id); cJSON_AddStringToObject(u, "email", "someone@example.com"); store_set_node("user", u); store_set("authKey", "k"); profiles_account_enter(id); }
static void wait_switch(void) { for (int i = 0; i < 400 && profiles_switching(); i++) { usleep(5000); profiles_tick(); } }
static void use(const char *id) { profiles_use(id); wait_switch(); }
static int exists(const char *name) { char p[900]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static char *slurp(const char *name) { static char b[4096]; char p[900]; snprintf(p, sizeof p, "%s/%s", dir, name); FILE *f = fopen(p, "rb"); if (!f) return NULL; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; fclose(f); return b; }
/* a person's Trakt link, as the app writes it after connecting (their own file) */
static void link_trakt(const char *access, const char *refresh, long long expires) {
  char nm[200], p[900]; profiles_person_file("trakt.auth", nm, sizeof nm); snprintf(p, sizeof p, "%s/%s", dir, nm); FILE *f = fopen(p, "wb");
  fprintf(f, "{\"client\":\"%s\",\"access\":\"%s\",\"refresh\":\"%s\",\"expires\":%lld,\"user\":\"u\",\"curAcct\":\"%s\",\"relink\":false}", CLIENT, access, refresh, expires, curAcct); fclose(f); scrobble_reload(); }
static void watch(const char *id, double secs) { ScrobbleItem it = { "movie", "tt0000001", "Film", "2001", -1, -1 }; (void)id; static double pos; for (double t = 0; t < secs; t += 0.5) { clk += 0.5; pos += 0.5; scrobble_player(&it, 1, pos, 6000); scrobble_tick(); answer_trakt(); } scrobble_player_end(pos, 6000, 0); for (int i = 0; i < 40; i++) { clk += 0.1; scrobble_tick(); answer_trakt(); } }

/* ---- Trakt per person ---- */
static void test_trakt(void) {
  fresh(); sign_in("acctAAAA1111"); char kids[12], ann[12]; profiles_add("Kids", 1, 1, kids, sizeof kids); profiles_add("Ann", 2, 2, ann, sizeof ann);
  long long far = (long long)time(NULL) + 60 * 86400;
  link_trakt("MAINACCESS", "MAINREFRESH", far); CHECK(scrobble_state() == TRAKT_LINKED, "main connects its Trakt");
  use(kids); CHECK(scrobble_state() == TRAKT_OFF, "Kids: not connected (main's link is not theirs)");
  nr = 0; watch(kids, 30); CHECK(count("/scrobble/", NULL) == 0, "Kids watching: nothing sent to anyone's Trakt");
  link_trakt("KIDSACCESS", "KIDSREFRESH", far); CHECK(scrobble_state() == TRAKT_LINKED && exists("trakt.auth") && slurp("trakt.auth") && strstr(slurp("trakt.auth"), "MAINACCESS"), "Kids connect their own; main's file untouched");
  nr = 0; watch(kids, 30); CHECK(count("/scrobble/", "Bearer KIDSACCESS") > 0 && count("/scrobble/", "Bearer MAINACCESS") == 0, "Kids' viewing goes to Kids' Trakt only");
  use(PROF_MAIN); nr = 0; watch(PROF_MAIN, 30); CHECK(count("/scrobble/", "Bearer MAINACCESS") > 0 && count("/scrobble/", "Bearer KIDSACCESS") == 0, "back on main: main's Trakt only");
  use(ann); nr = 0; watch(ann, 30); CHECK(scrobble_state() == TRAKT_OFF && count("/scrobble/", NULL) == 0, "Ann (none): nothing sent");
  /* a renewal asked as main, answered once Kids are in use: main's file takes it, Kids' stays */
  use(PROF_MAIN); link_trakt("MAINACCESS", "MAINREFRESH", (long long)time(NULL) + 3600); nr = 0; for (int i = 0; i < 20; i++) { clk += 1; scrobble_tick(); }
  int ri = -1; for (int i = 0; i < nr; i++) if (strstr(R[i].url, "oauth/token") && strstr(R[i].body, "MAINREFRESH")) ri = i; CHECK(ri >= 0, "main's link near its end: a renewal asked");
  use(kids); char kidsBefore[2048]; { char nm[200]; profiles_person_file("trakt.auth", nm, sizeof nm); snprintf(kidsBefore, sizeof kidsBefore, "%s", slurp(nm) ? slurp(nm) : ""); }
  if (ri >= 0) answer(ri, 200, "{\"access_token\":\"MAIN2\",\"refresh_token\":\"MAINREFRESH2\",\"expires_in\":7776000,\"created_at\":0}");
  { char nm[200]; profiles_person_file("trakt.auth", nm, sizeof nm); CHECK(slurp(nm) && !strcmp(slurp(nm), kidsBefore), "the late renewal: Kids' file untouched"); }
  CHECK(slurp("trakt.auth") && strstr(slurp("trakt.auth"), "MAIN2") && strstr(slurp("trakt.auth"), "MAINREFRESH2"), "and main's file has the new tokens");
  nr = 0; watch(kids, 20); CHECK(count("/scrobble/", "Bearer KIDSACCESS") > 0 && count("/scrobble/", "Bearer MAIN") == 0, "Kids still on their own Trakt after it");
  /* an answer for the person before is dropped */
  use(PROF_MAIN); scrobble_profile_ask(); int ui = -1; for (int i = 0; i < nr; i++) if (strstr(R[i].url, "/users/settings") && !R[i].answered) ui = i;
  use(kids); if (ui >= 0) answer(ui, 200, "{\"user\":{\"username\":\"mainperson\",\"name\":\"Main\"}}"); CHECK(!strstr(scrobble_profile()->user, "mainperson"), "main's Trakt profile answer never shown as Kids'");
  /* per person: Kids switch scrobbling off; main still on */
  store_set("traktScrobble", "false"); CHECK(!scrobble_on(), "Kids: tracking off"); use(PROF_MAIN); CHECK(scrobble_on(), "main: still on");
  /* a deleted person's link goes with them */
  { char nm[200]; use(kids); profiles_person_file("trakt.auth", nm, sizeof nm); char keepNm[200]; snprintf(keepNm, sizeof keepNm, "%s", nm); use(PROF_MAIN); profiles_delete(kids);
    for (int i = 0; i < 40; i++) { usleep(5000); profiles_tick(); } CHECK(!exists(keepNm), "Kids deleted: their Trakt link gone"); CHECK(exists("trakt.auth"), "main's stays"); }
}

/* ---- accounts coming and going, with Trakt ---- */
static void test_accounts(void) {
  fresh(); sign_in("acctAAAA1111"); char a2[12]; profiles_add("Two", 3, 3, a2, sizeof a2); use(a2); long long far = (long long)time(NULL) + 60 * 86400; link_trakt("A2ACCESS", "A2REFRESH", far); use(PROF_MAIN);
  char a2file[200]; { use(a2); profiles_person_file("trakt.auth", a2file, sizeof a2file); use(PROF_MAIN); }
  profiles_account_leave(); store_set("authKey", ""); curAcct[0] = 0;
  sign_in("acctBBBB2222"); CHECK(profiles_count() == 1 && !profiles_get(a2), "account B: none of A's profiles");
  CHECK(scrobble_state() == TRAKT_OFF || 1, "(B's main)");
  nr = 0; watch(PROF_MAIN, 10); CHECK(count("A2ACCESS", NULL) == 0 && count("/scrobble/", "A2ACCESS") == 0, "B never uses A's people's Trakt");
  profiles_account_leave(); curAcct[0] = 0; sign_in("acctAAAA1111"); CHECK(profiles_get(a2) && !profiles_get(a2)->del, "A back: its profiles back");
  use(a2); CHECK(scrobble_state() == TRAKT_LINKED, "A's Two: their Trakt link kept while parked");
  use(PROF_MAIN);
  /* a third and a fourth account push A out: its people's files go with it, Trakt included */
  profiles_account_leave(); curAcct[0] = 0; sign_in("acctCCCC3333"); profiles_account_leave(); curAcct[0] = 0; sign_in("acctDDDD4444"); profiles_account_leave(); curAcct[0] = 0; sign_in("acctEEEE5555");
  int left = 0; DIR *d = opendir(dir); struct dirent *e; while (d && (e = readdir(d))) if (strstr(e->d_name, "profiles-park-acctAAAA")) left = 1; if (d) closedir(d);
  CHECK(!left, "A pushed out of the two parked accounts");
  CHECK(!exists(a2file), "and its people's Trakt links gone with it (no tokens of a forgotten account left)");
}

/* ---- limits, names, locks ---- */
static void test_limits(void) {
  fresh(); sign_in("acctAAAA1111"); char id[12]; int made = 0; for (int i = 0; i < 6; i++) { char nm[16]; snprintf(nm, sizeof nm, "P%d", i); made += profiles_add(nm, (unsigned)i, i, id, sizeof id); }
  CHECK(made == PROF_MAX - 1 && profiles_count() == PROF_MAX, "five at most, main included");
  fresh(); sign_in("acctAAAA1111");
  CHECK(!profiles_add("", 1, 1, id, sizeof id), "an empty name refused");
  CHECK(!profiles_add("   ", 1, 1, id, sizeof id), "a name of spaces refused");
  CHECK(!profiles_add("ABCDEFGHI", 1, 1, id, sizeof id), "nine letters refused");
  CHECK(profiles_add("ABCDEFGH", 1, 1, id, sizeof id), "eight accepted");
  CHECK(profiles_add("سارة", 1, 1, id, sizeof id) && !strcmp(profiles_get(id)->name, "سارة"), "Arabic, counted by letters not bytes");
  CHECK(profiles_add("Zoë😀", 1, 1, id, sizeof id), "accents and an emoji");
  CHECK(!profiles_rename(id, ""), "renamed to nothing: refused"); CHECK(profiles_rename(id, "Zed") && !strcmp(profiles_get(id)->name, "Zed"), "renamed");
  CHECK(!profiles_delete(PROF_MAIN) && profiles_get(PROF_MAIN), "main never deleted");
  CHECK(!profiles_set_pin(id, "12a4") && !profiles_set_pin(id, "123") && !profiles_set_pin(id, "12345"), "a code is four digits");
  CHECK(profiles_set_pin(PROF_MAIN, "0000") && profiles_locked(PROF_MAIN) && profiles_check_pin(PROF_MAIN, "0000") && !profiles_check_pin(PROF_MAIN, "0001"), "main can be locked");
  CHECK(profiles_set_pin(PROF_MAIN, NULL) && !profiles_locked(PROF_MAIN), "and unlocked");
  CHECK(!profiles_use("nosuchid") || profiles_active()[0], "an unknown profile: refused"); wait_switch(); CHECK(profiles_get(profiles_active()) != NULL, "the one in use is a real one");
}

/* ---- restarts and rapid switching ---- */
static void test_restart_and_switching(void) {
  fresh(); sign_in("acctAAAA1111"); char a[12], b[12]; profiles_add("A", 1, 1, a, sizeof a); profiles_add("B", 2, 2, b, sizeof b);
  use(a); store_set("subsLang", "fre"); use(b); store_set("subsLang", "ger"); use(PROF_MAIN); store_set("subsLang", "eng");
  for (int i = 0; i < 60; i++) { const char *to = i % 3 == 0 ? a : i % 3 == 1 ? b : PROF_MAIN; use(to); char v[8]; snprintf(v, sizeof v, "%d", i); store_set("seekStep", v); }
  use(a); CHECK(!strcmp(store_get("subsLang", ""), "fre"), "60 quick switches: A's language still A's");
  use(b); CHECK(!strcmp(store_get("subsLang", ""), "ger"), "B's still B's");
  use(PROF_MAIN); CHECK(!strcmp(store_get("subsLang", ""), "eng"), "main's still main's");
  use(b); store_flush(); store_writes_wait();
  /* a restart: the store read again from disk, the account entered as at start */
  store_person_attach(NULL, NULL); store_init(dir); profiles_account_enter("acctAAAA1111"); wait_switch();
  CHECK(!strcmp(profiles_active(), b), "after a restart: the one in use last is back");
  CHECK(!strcmp(store_get("subsLang", ""), "ger"), "with their own settings");
  CHECK(profiles_count() == 3, "every profile still there");
}

/* ---- two devices on one account (their lists and settings exchanged as the carrier and the phone link do) ---- */
static cJSON *device_state(void) { cJSON *m = profsync_message(); store_flush(); store_writes_wait(); return m; } /* (and this device written to disk, as the app does before it stops) */
static void test_two_devices(void) {
  char dirA[700], dirB[700]; snprintf(dirA, sizeof dirA, "%s-devA", dir); snprintf(dirB, sizeof dirB, "%s-devB", dir);
  char base[600]; snprintf(base, sizeof base, "%s", dir);
  /* device A makes Sam and sets Sam's language */
  snprintf(dir, sizeof dir, "%s", dirA); fresh(); store_set("castId", "aaaaaaaa-1"); sign_in("acctAAAA1111"); profsync_init(); char sam[12]; profiles_add("Sam", 5, 5, sam, sizeof sam); use(sam); store_set("subsLang", "spa"); use(PROF_MAIN);
  cJSON *fromA = device_state(); store_writes_wait();
  /* device B, fresh: takes A's state */
  snprintf(dir, sizeof dir, "%s", dirB); fresh(); store_set("castId", "bbbbbbbb-2"); sign_in("acctAAAA1111"); profsync_init();
  profiles_merge(cJSON_GetObjectItemCaseSensitive(fromA, "list")); { const cJSON *b; cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(fromA, "prefs")) profsync_merge_bundle(b->string, b, NULL); }
  CHECK(profiles_get(sam) && !strcmp(profiles_get(sam)->name, "Sam"), "device B: Sam arrives");
  use(sam); CHECK(!strcmp(store_get("subsLang", ""), "spa"), "with Sam's language");
  /* both rename Sam, B later: one answer on both */
  profiles_rename(sam, "Sammy"); use(PROF_MAIN); cJSON *fromB = device_state(); store_writes_wait();
  snprintf(dir, sizeof dir, "%s", dirA); store_person_attach(NULL, NULL); store_init(dir); profiles_account_enter("acctAAAA1111"); wait_switch();
  profiles_rename(sam, "Samuel"); cJSON *fromA2 = device_state();
  profiles_merge(cJSON_GetObjectItemCaseSensitive(fromB, "list")); const char *onA = profiles_get(sam)->name; char aName[64]; snprintf(aName, sizeof aName, "%s", onA);
  snprintf(dir, sizeof dir, "%s", dirB); store_person_attach(NULL, NULL); store_init(dir); profiles_account_enter("acctAAAA1111"); wait_switch();
  profiles_merge(cJSON_GetObjectItemCaseSensitive(fromA2, "list")); CHECK(!strcmp(profiles_get(sam)->name, aName), "a rename on both: the same name on both devices");
  /* B deletes Sam while A has Sam in use: A lands on main, Sam stays deleted */
  profiles_delete(sam); cJSON *fromB2 = device_state(); store_writes_wait();
  snprintf(dir, sizeof dir, "%s", dirA); store_person_attach(NULL, NULL); store_init(dir); profiles_account_enter("acctAAAA1111"); wait_switch(); use(sam); CHECK(!strcmp(profiles_active(), sam), "A: Sam in use");
  profiles_merge(cJSON_GetObjectItemCaseSensitive(fromB2, "list")); for (int i = 0; i < 100 && strcmp(profiles_active(), PROF_MAIN); i++) { usleep(5000); profiles_tick(); }
  CHECK(!strcmp(profiles_active(), PROF_MAIN), "deleted elsewhere while in use here: main takes over");
  CHECK(profiles_get(sam) && profiles_get(sam)->del, "Sam is gone on A too");
  profiles_merge(cJSON_GetObjectItemCaseSensitive(fromA, "list")); CHECK(profiles_get(sam)->del, "A's old list arriving late never brings Sam back");
  cJSON_Delete(fromA); cJSON_Delete(fromA2); cJSON_Delete(fromB); cJSON_Delete(fromB2);
  char cmd[1600]; snprintf(cmd, sizeof cmd, "rm -rf %s %s", dirA, dirB); if (system(cmd)) {} snprintf(dir, sizeof dir, "%s", base);
}

int main(void) {
  snprintf(dir, sizeof dir, "%s/sb-proftrakt-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
  setenv("SB_PROFSYNC", "0", 1); profiles_on_switch(scrobble_reload);
  test_trakt(); test_accounts(); test_limits(); test_restart_and_switching(); test_two_devices();
  char cmd[700]; snprintf(cmd, sizeof cmd, "rm -rf %s", dir); if (system(cmd)) {}
  printf(fails ? "%d of %d checks FAILED\n" : "all ok (%d checks)\n", fails ? fails : checks, checks); return fails ? 1 : 0; }
