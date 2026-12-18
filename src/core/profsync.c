/* The profiles' exchange (see profsync.h): bundles of a person's preferences with a revision per value, the one merge
   rule, the "profiles" message, an extra profile's library over the link. */
#include "core/profsync.h"
#include "core/profiles.h"
#include "core/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SHOW_CAP 300
#define PLIB_STEP 50
static int applying; /* values put here from elsewhere: they keep the revision they came with */
static unsigned serial = 1; /* bumps with every change of what travels (the carrier writes only after one) */
unsigned profsync_serial(void) { return serial; }
static int derived(const char *k) { return !strcmp(k, "enableNextVideo") || !strcmp(k, "enableDefaultAudioTrack"); }
static const char *ps(const cJSON *o, const char *k, const char *d) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) && v->valuestring ? v->valuestring : d; }
static int newer(long long r, const char *by, long long lr, const char *lby) { return r > lr || (r == lr && strcmp(by ? by : "", lby ? lby : "") > 0); }

/* ---- revisions: in the account's list of profiles ("rev": { id: { key: [r, by] } }), only while it has profiles ---- */
static cJSON *rev_node(const char *id, int make) {
  cJSON *p = store_root_node("profiles"); if (!cJSON_IsObject(p)) return NULL;
  cJSON *r = cJSON_GetObjectItemCaseSensitive(p, "rev"); if (!cJSON_IsObject(r)) { if (!make) return NULL; cJSON_DeleteItemFromObjectCaseSensitive(p, "rev"); r = cJSON_AddObjectToObject(p, "rev"); }
  cJSON *o = cJSON_GetObjectItemCaseSensitive(r, id); if (!cJSON_IsObject(o)) { if (!make) return NULL; cJSON_DeleteItemFromObjectCaseSensitive(r, id); o = cJSON_AddObjectToObject(r, id); }
  return o; }
static long long rev_get(const char *id, const char *k, const char **by) {
  const cJSON *o = rev_node(id, 0), *a = o ? cJSON_GetObjectItemCaseSensitive(o, k) : NULL; if (by) *by = "";
  if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) < 2) return 0; const cJSON *b = cJSON_GetArrayItem(a, 1); if (by && cJSON_IsString(b)) *by = b->valuestring;
  return (long long)cJSON_GetArrayItem(a, 0)->valuedouble; }
static void rev_put(const char *id, const char *k, long long r, const char *by) {
  cJSON *o = rev_node(id, 1); if (!o) return; cJSON *a = cJSON_CreateArray(); cJSON_AddItemToArray(a, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(a, cJSON_CreateString(by ? by : ""));
  cJSON_DeleteItemFromObjectCaseSensitive(o, k); cJSON_AddItemToObject(o, k, a); store_root_set_node("profiles", store_root_node("profiles")); }
static void rev_drop(const char *id) { cJSON *p = store_root_node("profiles"), *r = cJSON_IsObject(p) ? cJSON_GetObjectItemCaseSensitive(p, "rev") : NULL; if (r && cJSON_GetObjectItemCaseSensitive(r, id)) { cJSON_DeleteItemFromObjectCaseSensitive(r, id); store_root_set_node("profiles", p); } }
/* a person's key families: one key per film (its picture size) or per addon (on or off), each with its own revision,
   carried in the bundle under their own name */
static const struct { const char *pre, *bun; int vmax; } KF[] = { { "aspect_", "aspect", 32 }, { "adOn_", "addons", 8 } };
#define NKF ((int)(sizeof KF / sizeof *KF))
static int kfam(const char *k) { for (int i = 0; k && i < NKF; i++) if (!strncmp(k, KF[i].pre, strlen(KF[i].pre))) return i; return -1; }
static int travels(const char *k) { return k && !derived(k) && (store_is_person_pref(k) || kfam(k) >= 0); }
static const char *const FAM[] = { "cwHide", "upHide", "twHide", "twPbDrop", "showPrefs", "tasteMarks", "tasteStarts", NULL }; /* a person's sets: each entry its own revision (see the sets below); Taste's marks and starts too */
static int fam_of(const char *k) { for (int i = 0; k && FAM[i]; i++) if (!strcmp(FAM[i], k)) return i; return -1; }
static void set_diff(const char *id, int f, const cJSON *node);
static void on_set(const char *k) { if (applying || !profiles_on()) return; int f = fam_of(k); if (f >= 0 || travels(k)) serial++;
  if (f >= 0) { set_diff(profiles_active(), f, store_node(k)); return; } /* (which entries changed: each its own revision) */
  if (travels(k)) rev_put(profiles_active(), k, profiles_next_rev(), profiles_device()); }
void profsync_init(void) { store_on_person_set(on_set); }

/* ---- a person's values wherever they are: the one in use (the store), main while another is in use (the root), an
   extra profile not in use (its file) ---- */
typedef struct { int kind; cJSON *t; char file[1200]; int dirty; } Src;
static int src_open(Src *s, const char *id) {
  memset(s, 0, sizeof *s); const Profile *p = profiles_get(id); if (!p || p->del) return 0;
  if (!strcmp(id, profiles_active())) { s->kind = 0; s->t = store_tree(0); return s->t != NULL; }
  if (!strcmp(id, PROF_MAIN)) { s->kind = 1; s->t = store_tree(1); return s->t != NULL; }
  s->kind = 2; profiles_file_of(id, s->file, sizeof s->file); store_writes_wait(); /* (what the store let go of it written first) */
  s->t = store_read_json(s->file, NULL); if (!cJSON_IsObject(s->t)) { cJSON_Delete(s->t); s->t = cJSON_CreateObject(); } return 1; }
static void src_close(Src *s) { if (s->kind == 2) { if (s->dirty) store_write_json(s->file, s->t); cJSON_Delete(s->t); } memset(s, 0, sizeof *s); }
static const cJSON *src_get(const Src *s, const char *k) { return cJSON_GetObjectItemCaseSensitive(s->t, k); }
static void src_set(Src *s, const char *k, cJSON *v) { /* v taken; a string or a node */
  applying++;
  if (s->kind == 0) { if (cJSON_IsString(v)) { store_set(k, v->valuestring); cJSON_Delete(v); } else store_set_node(k, v); }
  else if (s->kind == 1) { if (cJSON_IsString(v)) { store_root_set(k, v->valuestring); cJSON_Delete(v); } else store_root_set_node(k, v); }
  else { cJSON_DeleteItemFromObjectCaseSensitive(s->t, k); cJSON_AddItemToObject(s->t, k, v); s->dirty = 1; }
  applying--; }

/* ---- bundles ---- */
static cJSON *triple(cJSON *v, long long r, const char *by) { cJSON *a = cJSON_CreateArray(); cJSON_AddItemToArray(a, v); cJSON_AddItemToArray(a, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(a, cJSON_CreateString(by)); return a; }
cJSON *profsync_bundle(const char *id) {
  Src s; if (!src_open(&s, id)) return NULL;
  cJSON *b = cJSON_CreateObject(); cJSON_AddNumberToObject(b, "v", 1); cJSON *k = cJSON_AddObjectToObject(b, "k");
  for (int i = 0; store_person_key_at(i); i++) { const char *key = store_person_key_at(i); if (!travels(key)) continue;
    const cJSON *v = src_get(&s, key); if (!cJSON_IsString(v)) continue; const char *by; long long r = rev_get(id, key, &by); cJSON_AddItemToObject(k, key, triple(cJSON_CreateString(v->valuestring), r, by)); }
  for (int f = 0; f < NKF; f++) { cJSON *fo = cJSON_AddObjectToObject(b, KF[f].bun); const cJSON *e; int n = 0; size_t pl = strlen(KF[f].pre);
    cJSON_ArrayForEach(e, s.t) if (e->string && !strncmp(e->string, KF[f].pre, pl) && cJSON_IsString(e) && n < SHOW_CAP) { const char *by; long long r = rev_get(id, e->string, &by); cJSON_AddItemToObject(fo, e->string + pl, triple(cJSON_CreateString(e->valuestring), r, by)); n++; } }
  src_close(&s); return b; }
static int take_triple(const cJSON *a, const cJSON **v, long long *r, const char **by) { if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) < 3) return 0; *v = cJSON_GetArrayItem(a, 0); const cJSON *rr = cJSON_GetArrayItem(a, 1), *bb = cJSON_GetArrayItem(a, 2);
  if (!cJSON_IsNumber(rr) || !cJSON_IsString(bb) || rr->valuedouble < 0) return 0; *r = (long long)rr->valuedouble; *by = bb->valuestring; return 1; }
int profsync_merge_bundle(const char *id, const cJSON *b, int *mineNewer) {
  if (!cJSON_IsObject(b)) return 0; Src s; if (!src_open(&s, id)) return 0; int ch = 0, mine = 0;
  const cJSON *k = cJSON_GetObjectItemCaseSensitive(b, "k"), *e;
  /* the preferences, one by one */
  cJSON_ArrayForEach(e, k) { const cJSON *v; long long r; const char *by; if (!e->string || !travels(e->string) || !take_triple(e, &v, &r, &by) || !cJSON_IsString(v) || strlen(v->valuestring) >= 64) continue;
    profiles_saw_rev(r); const char *lby; long long lr = rev_get(id, e->string, &lby); const cJSON *cur = src_get(&s, e->string);
    if (newer(r, by, lr, lby)) { if (!cJSON_IsString(cur) || strcmp(cur->valuestring, v->valuestring)) { src_set(&s, e->string, cJSON_CreateString(v->valuestring)); ch++; } rev_put(id, e->string, r, by); }
    else if (newer(lr, lby, r, by)) mine = 1; }
  for (int i = 0; store_person_key_at(i); i++) { const char *key = store_person_key_at(i); if (!travels(key)) continue; /* (something here the other side has not) */
    if (cJSON_IsString(src_get(&s, key)) && rev_get(id, key, NULL) > 0 && !cJSON_GetObjectItemCaseSensitive(k, key)) mine = 1; }
  /* the key families: the picture size per title, each addon on or off */
  for (int f = 0; f < NKF; f++) { const cJSON *fo = cJSON_GetObjectItemCaseSensitive(b, KF[f].bun); size_t pl = strlen(KF[f].pre);
    cJSON_ArrayForEach(e, fo) { const cJSON *v; long long r; const char *by; if (!e->string || strlen(e->string) > 150 || !take_triple(e, &v, &r, &by) || !cJSON_IsString(v) || (int)strlen(v->valuestring) >= KF[f].vmax) continue; profiles_saw_rev(r); /* (an addon's key can be its address: up to 150) */
      char key[200]; snprintf(key, sizeof key, "%s%s", KF[f].pre, e->string); const char *lby; long long lr = rev_get(id, key, &lby);
      if (newer(r, by, lr, lby)) { const cJSON *cur = src_get(&s, key); if (!cJSON_IsString(cur) || strcmp(cur->valuestring, v->valuestring)) { src_set(&s, key, cJSON_CreateString(v->valuestring)); ch++; } rev_put(id, key, r, by); }
      else if (newer(lr, lby, r, by)) mine = 1; }
    cJSON_ArrayForEach(e, s.t) if (e->string && !strncmp(e->string, KF[f].pre, pl) && rev_get(id, e->string, NULL) > 0 && !cJSON_GetObjectItemCaseSensitive(fo, e->string + pl)) mine = 1; }
  src_close(&s); if (mineNewer && mine) *mineNewer = 1; if (ch) serial++; return ch; }

/* ---- the message ---- */
cJSON *profsync_message(void) {
  if (!profiles_on()) return NULL;
  cJSON *m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "profiles"); cJSON_AddNumberToObject(m, "v", 1); cJSON_AddItemToObject(m, "list", profiles_list_json());
  cJSON *pr = cJSON_AddObjectToObject(m, "prefs"); for (int i = 0; i < profiles_count(); i++) { const Profile *p = profiles_at(i); cJSON *b = profsync_bundle(p->id); if (b) cJSON_AddItemToObject(pr, p->id, b); }
  cJSON_AddStringToObject(m, "active", profiles_active()); return m; }
int profsync_take(const cJSON *msg, int *reply) {
  if (reply) *reply = 0; const cJSON *list = cJSON_GetObjectItemCaseSensitive(msg, "list"), *e; if (!cJSON_IsArray(list)) return -1;
  int liveIn = 0; cJSON_ArrayForEach(e, list) if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(e, "del")) && !(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(e, "del")) && cJSON_GetObjectItemCaseSensitive(e, "del")->valuedouble != 0)) liveIn++;
  if (!profiles_on() && liveIn < 2 && !store_root_node("profiles")) return -1; /* (rule 1: nothing made here for a list of one) */
  int mine = 0;
  /* records this side has newer, or the other lacks */
  cJSON *loc = profiles_list_json(); const cJSON *l;
  cJSON_ArrayForEach(l, loc) { const char *id = ps(l, "id", ""); const cJSON *in = NULL; cJSON_ArrayForEach(e, list) if (!strcmp(ps(e, "id", ""), id)) { in = e; break; }
    const cJSON *lr = cJSON_GetObjectItemCaseSensitive(l, "r"), *ir = in ? cJSON_GetObjectItemCaseSensitive(in, "r") : NULL;
    if (!in || newer(lr ? (long long)lr->valuedouble : 0, ps(l, "by", ""), ir ? (long long)ir->valuedouble : 0, ps(in, "by", ""))) mine = 1; }
  cJSON_Delete(loc);
  int ch = profiles_merge(list);
  const cJSON *pr = cJSON_GetObjectItemCaseSensitive(msg, "prefs");
  for (int i = 0; i < profiles_count(); i++) { const Profile *p = profiles_at(i); const cJSON *b = cJSON_GetObjectItemCaseSensitive(pr, p->id);
    if (b) ch += profsync_merge_bundle(p->id, b, &mine); else { cJSON *mb = profsync_bundle(p->id); if (mb && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(mb, "k"))) mine = 1; cJSON_Delete(mb); } }
  /* a deleted profile's revisions go with it */
  cJSON *all = profiles_list_json(); cJSON_ArrayForEach(l, all) if (cJSON_GetObjectItemCaseSensitive(l, "del")) rev_drop(ps(l, "id", "")); cJSON_Delete(all);
  if (reply) *reply = mine; if (ch) fprintf(stderr, "[profsync] taken: %d changed%s\n", ch, mine ? ", ours told back" : ""); return ch; }

/* ---- an extra profile's library ---- */
int profsync_lib_ok(const char *id) { const Profile *p = id ? profiles_get(id) : NULL; return p && !p->del && strcmp(id, PROF_MAIN) != 0; }
static int hidden(const char *id) { extern int profcarry_ours(const char *id); return !id || profcarry_ours(id); } /* (the app's own entries, sealed or from before) */
cJSON *profsync_plib_meta(const char *id) {
  if (!profsync_lib_ok(id)) return NULL; Src s; if (!src_open(&s, id)) return NULL;
  cJSON *m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "plib"); cJSON_AddStringToObject(m, "id", id); cJSON *a = cJSON_AddArrayToObject(m, "meta");
  const cJSON *lib = src_get(&s, "lib"), *it; cJSON_ArrayForEach(it, lib) { const char *tid = ps(it, "_id", NULL); if (hidden(tid)) continue; cJSON *row = cJSON_CreateArray(); cJSON_AddItemToArray(row, cJSON_CreateString(tid)); cJSON_AddItemToArray(row, cJSON_CreateString(ps(it, "_mtime", ""))); cJSON_AddItemToArray(a, row); }
  src_close(&s); return m; }
typedef struct { const cJSON *it; const char *mt; } Out;
static int out_newest(const void *a, const void *b) { return strcmp(((const Out *)b)->mt, ((const Out *)a)->mt); }
cJSON *profsync_plib_items(const char *id, const cJSON *remoteMeta) {
  if (!profsync_lib_ok(id)) return NULL; Src s; if (!src_open(&s, id)) return NULL;
  const cJSON *lib = src_get(&s, "lib"), *it; int n = cJSON_GetArraySize(lib); Out *o = malloc(sizeof *o * (size_t)(n ? n : 1)); int no = 0;
  if (o) cJSON_ArrayForEach(it, lib) { const char *tid = ps(it, "_id", NULL), *mt = ps(it, "_mtime", ""); if (hidden(tid)) continue; const char *rm = NULL; const cJSON *row;
    cJSON_ArrayForEach(row, remoteMeta) if (cJSON_IsArray(row) && cJSON_GetArraySize(row) >= 2 && cJSON_IsString(cJSON_GetArrayItem(row, 0)) && !strcmp(cJSON_GetArrayItem(row, 0)->valuestring, tid)) { const cJSON *x = cJSON_GetArrayItem(row, 1); rm = cJSON_IsString(x) ? x->valuestring : ""; break; }
    if (!rm || strcmp(mt, rm) > 0) { o[no].it = it; o[no].mt = mt; no++; } }
  cJSON *m = NULL;
  if (no) { qsort(o, (size_t)no, sizeof *o, out_newest); m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "plibitems"); cJSON_AddStringToObject(m, "id", id); cJSON *a = cJSON_AddArrayToObject(m, "items");
    for (int i = 0; i < no && i < PLIB_STEP; i++) cJSON_AddItemToArray(a, cJSON_Duplicate(o[i].it, 1)); }
  free(o); src_close(&s); return m; }
int profsync_plib_take(const char *id, const cJSON *items) {
  if (!profsync_lib_ok(id) || !cJSON_IsArray(items)) return 0; Src s; if (!src_open(&s, id)) return 0;
  const cJSON *cur = src_get(&s, "lib"); cJSON *lib = cJSON_IsObject(cur) ? cJSON_Duplicate(cur, 1) : cJSON_CreateObject(); int ch = 0; const cJSON *it;
  cJSON_ArrayForEach(it, items) { const char *tid = ps(it, "_id", NULL), *mt = ps(it, "_mtime", ""); if (hidden(tid) || !cJSON_IsObject(it) || strlen(tid) > 200) continue;
    const cJSON *l = cJSON_GetObjectItemCaseSensitive(lib, tid); if (l && strcmp(mt, ps(l, "_mtime", "")) <= 0) continue;
    cJSON_DeleteItemFromObjectCaseSensitive(lib, tid); cJSON_AddItemToObject(lib, tid, cJSON_Duplicate(it, 1)); ch++; }
  if (ch) { serial++; src_set(&s, "lib", lib); fprintf(stderr, "[profsync] %s: %d library titles taken\n", id, ch); } else cJSON_Delete(lib);
  src_close(&s); return ch; }

/* ---- a person's sets: the dismissals (cwHide, upHide, twHide, twPbDrop) and the per-show choices (showPrefs) ----
   Each entry has its own revision in "rev" under "<set>\t<key>": [r, by, h] (h: a hash of its data) or, for one taken
   away, [r, by, 0, t] (a tombstone: a stale device cannot bring it back; t, this device's clock, only to forget it after
   a while). Exchanged as the library is: {"t":"pset","id","meta":[[k, r, by]]}, then {"t":"psetitems","id","items":
   [[k, data|null, r, by]]} for what the other side lacks or has older; each entry's own data travels untouched. */
#define SET_STEP 200
static unsigned hjson(const cJSON *v) { char *x = cJSON_PrintUnformatted(v); unsigned h = 2166136261u; for (const char *p = x; p && *p; p++) h = (h ^ (unsigned char)*p) * 16777619u; free(x); return h | 1; }
static double now_s(void) { return (double)time(NULL); }
static double tomb_keep(int f) { return f == 1 || f == 3 ? 40 * 86400.0 : 400 * 86400.0; } /* (as the lists forget: Upcoming and Trakt's dropped ones soon, the rest after a year) */
/* the set as an object of entries (twPbDrop, an array of numbers: its numbers as keys) */
static cJSON *set_obj(const cJSON *node, int f) { cJSON *o = cJSON_CreateObject(); const cJSON *e;
  if (f == 3) { cJSON_ArrayForEach(e, node) if (cJSON_IsNumber(e)) { char k[32]; snprintf(k, sizeof k, "%.0f", e->valuedouble); if (!cJSON_GetObjectItemCaseSensitive(o, k)) cJSON_AddItemToObject(o, k, cJSON_CreateTrue()); } }
  else if (cJSON_IsObject(node)) cJSON_ArrayForEach(e, node) if (e->string && strlen(e->string) < 200) cJSON_AddItemToObject(o, e->string, cJSON_Duplicate(e, 1));
  return o; }
static cJSON *set_node(const cJSON *o, int f) { if (f != 3) return cJSON_Duplicate(o, 1); cJSON *a = cJSON_CreateArray(); const cJSON *e; cJSON_ArrayForEach(e, o) cJSON_AddItemToArray(a, cJSON_CreateNumber(atof(e->string))); return a; }
static void rk(char *out, size_t cap, int f, const char *key) { snprintf(out, cap, "%s\t%s", FAM[f], key); }
static void rev_put4(const char *id, const char *k, long long r, const char *by, unsigned h, double t) {
  cJSON *o = rev_node(id, 1); if (!o) return; cJSON *a = cJSON_CreateArray(); cJSON_AddItemToArray(a, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(a, cJSON_CreateString(by ? by : "")); cJSON_AddItemToArray(a, cJSON_CreateNumber((double)h));
  if (!h) cJSON_AddItemToArray(a, cJSON_CreateNumber(t)); cJSON_DeleteItemFromObjectCaseSensitive(o, k); cJSON_AddItemToObject(o, k, a); store_root_set_node("profiles", store_root_node("profiles")); }
static int rev_get4(const char *id, const char *k, long long *r, const char **by, unsigned *h) { const cJSON *o = rev_node(id, 0), *a = o ? cJSON_GetObjectItemCaseSensitive(o, k) : NULL;
  if (!cJSON_IsArray(a) || cJSON_GetArraySize(a) < 3) return 0; *r = (long long)cJSON_GetArrayItem(a, 0)->valuedouble; const cJSON *b = cJSON_GetArrayItem(a, 1); *by = cJSON_IsString(b) ? b->valuestring : ""; *h = (unsigned)cJSON_GetArrayItem(a, 2)->valuedouble; return 1; }
/* a change made here: each entry new or changed gets a revision, each one gone a tombstone; old tombstones forgotten */
static void set_diff(const char *id, int f, const cJSON *node) {
  cJSON *o = set_obj(node, f), *e; char k[260]; int ch = 0;
  cJSON_ArrayForEach(e, o) { rk(k, sizeof k, f, e->string); long long r; const char *by; unsigned h0, h = hjson(e); if (!rev_get4(id, k, &r, &by, &h0) || h0 != h) { rev_put4(id, k, profiles_next_rev(), profiles_device(), h, 0); ch++; } }
  cJSON *rv = rev_node(id, 0); size_t fl = strlen(FAM[f]);
  if (rv) { cJSON *a = rv->child; while (a) { cJSON *nx = a->next; if (a->string && !strncmp(a->string, FAM[f], fl) && a->string[fl] == '\t') { const char *key = a->string + fl + 1; int sz = cJSON_GetArraySize(a); unsigned h = sz >= 3 ? (unsigned)cJSON_GetArrayItem(a, 2)->valuedouble : 0;
        if (h && !cJSON_GetObjectItemCaseSensitive(o, key)) { char kk[260]; snprintf(kk, sizeof kk, "%s", a->string); nx = a->next; rev_put4(id, kk, profiles_next_rev(), profiles_device(), 0, now_s()); ch++; } /* (taken away here) */
        else if (!h && sz >= 4 && now_s() - cJSON_GetArrayItem(a, 3)->valuedouble > tomb_keep(f)) { cJSON_Delete(cJSON_DetachItemViaPointer(rv, a)); ch++; } } a = nx; }
    if (ch) store_root_set_node("profiles", store_root_node("profiles")); }
  cJSON_Delete(o); }
cJSON *profsync_set_meta(const char *id) {
  Src s; if (!src_open(&s, id)) return NULL; cJSON *m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "pset"); cJSON_AddStringToObject(m, "id", id); cJSON *a = cJSON_AddArrayToObject(m, "meta");
  for (int f = 0; FAM[f]; f++) { cJSON *o = set_obj(src_get(&s, FAM[f]), f), *e; if (profiles_on()) set_diff(id, f, src_get(&s, FAM[f])); /* (anything changed before revisions were kept: stamped now) */
    cJSON_ArrayForEach(e, o) { char k[260]; rk(k, sizeof k, f, e->string); long long r = 0; const char *by = ""; unsigned h; rev_get4(id, k, &r, &by, &h); cJSON *row = cJSON_CreateArray(); cJSON_AddItemToArray(row, cJSON_CreateString(k)); cJSON_AddItemToArray(row, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(row, cJSON_CreateString(by)); cJSON_AddItemToArray(a, row); }
    cJSON_Delete(o); }
  const cJSON *rv = rev_node(id, 0), *e; /* the tombstones: the other side drops what was taken away here */
  cJSON_ArrayForEach(e, rv) { if (!e->string || !strchr(e->string, '\t') || cJSON_GetArraySize(e) < 3 || (unsigned)cJSON_GetArrayItem(e, 2)->valuedouble) continue; cJSON *row = cJSON_CreateArray(); cJSON_AddItemToArray(row, cJSON_CreateString(e->string)); cJSON_AddItemToArray(row, cJSON_CreateNumber(cJSON_GetArrayItem(e, 0)->valuedouble)); cJSON_AddItemToArray(row, cJSON_Duplicate(cJSON_GetArrayItem(e, 1), 1)); cJSON_AddItemToArray(a, row); }
  src_close(&s); return m; }
static int split(const char *k, int *f, const char **key) { const char *t = strchr(k, '\t'); if (!t) return 0; for (int i = 0; FAM[i]; i++) if ((size_t)(t - k) == strlen(FAM[i]) && !strncmp(k, FAM[i], (size_t)(t - k))) { *f = i; *key = t + 1; return strlen(*key) > 0 && strlen(*key) < 200; } return 0; }
cJSON *profsync_set_items(const char *id, const cJSON *remoteMeta) {
  Src s; if (!src_open(&s, id)) return NULL; cJSON *objs[8] = { 0 }; for (int f = 0; FAM[f]; f++) objs[f] = set_obj(src_get(&s, FAM[f]), f);
  cJSON *m = NULL, *items = NULL; int n = 0; const cJSON *rv = rev_node(id, 0), *e;
  /* every entry this side knows (the live ones and the tombstones), against the other side's revision */
  for (int pass = 0; pass < 2 && n < SET_STEP; pass++) {
    const cJSON *list = pass == 0 ? NULL : rv;
    if (pass == 0) { for (int f = 0; FAM[f] && n < SET_STEP; f++) cJSON_ArrayForEach(e, objs[f]) { if (n >= SET_STEP) break; char k[260]; rk(k, sizeof k, f, e->string); long long r = 0; const char *by = ""; unsigned h; rev_get4(id, k, &r, &by, &h);
        long long rr = -1; const char *rb = ""; const cJSON *row; cJSON_ArrayForEach(row, remoteMeta) if (cJSON_GetArraySize(row) >= 3 && cJSON_IsString(cJSON_GetArrayItem(row, 0)) && !strcmp(cJSON_GetArrayItem(row, 0)->valuestring, k)) { rr = (long long)cJSON_GetArrayItem(row, 1)->valuedouble; rb = cJSON_IsString(cJSON_GetArrayItem(row, 2)) ? cJSON_GetArrayItem(row, 2)->valuestring : ""; break; }
        if (rr >= 0 && !newer(r, by, rr, rb)) continue;
        if (!m) { m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "psetitems"); cJSON_AddStringToObject(m, "id", id); items = cJSON_AddArrayToObject(m, "items"); }
        cJSON *it = cJSON_CreateArray(); cJSON_AddItemToArray(it, cJSON_CreateString(k)); cJSON_AddItemToArray(it, cJSON_Duplicate(e, 1)); cJSON_AddItemToArray(it, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(it, cJSON_CreateString(by)); cJSON_AddItemToArray(items, it); n++; } }
    else cJSON_ArrayForEach(e, list) { if (n >= SET_STEP) break; if (!e->string || !strchr(e->string, '\t') || cJSON_GetArraySize(e) < 3 || (unsigned)cJSON_GetArrayItem(e, 2)->valuedouble) continue;
        long long r = (long long)cJSON_GetArrayItem(e, 0)->valuedouble; const char *by = cJSON_IsString(cJSON_GetArrayItem(e, 1)) ? cJSON_GetArrayItem(e, 1)->valuestring : "";
        long long rr = -1; const char *rb = ""; const cJSON *row; cJSON_ArrayForEach(row, remoteMeta) if (cJSON_GetArraySize(row) >= 3 && cJSON_IsString(cJSON_GetArrayItem(row, 0)) && !strcmp(cJSON_GetArrayItem(row, 0)->valuestring, e->string)) { rr = (long long)cJSON_GetArrayItem(row, 1)->valuedouble; rb = cJSON_IsString(cJSON_GetArrayItem(row, 2)) ? cJSON_GetArrayItem(row, 2)->valuestring : ""; break; }
        if (rr < 0 || !newer(r, by, rr, rb)) continue; /* (the other side never had it, or has it newer: nothing to say) */
        if (!m) { m = cJSON_CreateObject(); cJSON_AddStringToObject(m, "t", "psetitems"); cJSON_AddStringToObject(m, "id", id); items = cJSON_AddArrayToObject(m, "items"); }
        cJSON *it = cJSON_CreateArray(); cJSON_AddItemToArray(it, cJSON_CreateString(e->string)); cJSON_AddItemToArray(it, cJSON_CreateNull()); cJSON_AddItemToArray(it, cJSON_CreateNumber((double)r)); cJSON_AddItemToArray(it, cJSON_CreateString(by)); cJSON_AddItemToArray(items, it); n++; } }
  for (int f = 0; FAM[f]; f++) cJSON_Delete(objs[f]); src_close(&s); return m; }
int profsync_set_take(const char *id, const cJSON *items) {
  if (!cJSON_IsArray(items)) return 0; Src s; if (!src_open(&s, id)) return 0; cJSON *objs[8] = { 0 }; int dirty[8] = { 0 }, ch = 0; for (int f = 0; FAM[f]; f++) objs[f] = set_obj(src_get(&s, FAM[f]), f);
  const cJSON *it; applying++;
  cJSON_ArrayForEach(it, items) { if (cJSON_GetArraySize(it) < 4) continue; const cJSON *kk = cJSON_GetArrayItem(it, 0), *v = cJSON_GetArrayItem(it, 1), *rr = cJSON_GetArrayItem(it, 2), *bb = cJSON_GetArrayItem(it, 3);
    int f; const char *key; if (!cJSON_IsString(kk) || !cJSON_IsNumber(rr) || !cJSON_IsString(bb) || !split(kk->valuestring, &f, &key)) continue;
    long long r = (long long)rr->valuedouble; profiles_saw_rev(r); long long lr = -1; const char *lb = ""; unsigned lh; rev_get4(id, kk->valuestring, &lr, &lb, &lh);
    if (!newer(r, bb->valuestring, lr, lb)) continue; char k2[260]; snprintf(k2, sizeof k2, "%s", kk->valuestring);
    if (cJSON_IsNull(v)) { if (cJSON_GetObjectItemCaseSensitive(objs[f], key)) { cJSON_DeleteItemFromObjectCaseSensitive(objs[f], key); dirty[f] = 1; ch++; } rev_put4(id, k2, r, bb->valuestring, 0, now_s()); }
    else { if (f == 3 && !cJSON_IsTrue(v)) continue; unsigned h = hjson(v); const cJSON *cur = cJSON_GetObjectItemCaseSensitive(objs[f], key); if (!cur || hjson(cur) != h) { cJSON_DeleteItemFromObjectCaseSensitive(objs[f], key); cJSON_AddItemToObject(objs[f], key, cJSON_Duplicate(v, 1)); dirty[f] = 1; ch++; } rev_put4(id, k2, r, bb->valuestring, h, 0); } }
  for (int f = 0; FAM[f]; f++) { if (dirty[f]) src_set(&s, FAM[f], set_node(objs[f], f)); cJSON_Delete(objs[f]); }
  applying--; src_close(&s); if (ch) { serial++; fprintf(stderr, "[profsync] %s: %d dismissals and choices taken\n", id, ch); } return ch; }
