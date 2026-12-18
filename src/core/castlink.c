/* The cast receiver (core/cast.c) joined to this app: a phone's play goes through the player (its subtitles, the
   moment to start at), its keys through the app's own keys; the pairing code shows on a small glass pill at the top,
   and a phone connecting or going is said once. */
#include "screens/saver.h"
#include "core/castlink.h"
#include "core/net.h"
#include "core/seekprev.h"
#include "core/cast.h"
#include "core/app.h"
#include "core/keys.h"
#include "core/store.h"
#include "core/i18n.h"
#include "core/update.h"
#include "screens/player.h"
#include "core/live.h"
#include "screens/settings.h"
#include "screens/board.h"
#include "screens/btrailer.h"
#include "cJSON.h"
#include "core/profiles.h"
#include "core/profsync.h"
#include "core/scrobble.h"
#include "screens/whos.h"
#include <stdlib.h>
#include "ui/gfx.h"
#include "ui/text.h"
#include "ui/glass.h"
#include "platform/plat.h"
#include <stdio.h>
#include <string.h>

static char codeNow[8], castTitle[256]; static Tween codeA;

static const char *tv_name(void) { return plat_device_name(); }
/* a channel a phone started that will not play: the phone told why (its remote leaves "loading"), in this TV's words */
static void on_live_fail(const char *id, const char *code, int back) { if (!cast_phones()) return; fprintf(stderr, "[cast] channel %s did not play (%s)%s: phones told\n", id, code, back ? ", the one before plays on" : "");
  cast_error(T("This channel isn't broadcasting right now"), code, id, back); }
static void on_pv(int st, const unsigned char *b, size_t n, void *ud) { char *k = ud; if (st >= 200 && st < 300 && b && n && sp_import(k, b, n)) sp_reload(k); else fprintf(stderr, "[cast] the phone's seek previews not taken (%d, %zu bytes)\n", st, n); free(k); }
static void play_now(const CastPlay *p) {
  app_activity(); app_overlay_close(); /* (the guide or a card open: closed, the film is not hidden behind it) */
  snprintf(castTitle, sizeof castTitle, "%s", p->title);
  if (live_type(p->type) && *p->id) { /* a channel from a phone: started as one picked here (its own stream found, the channel player, Up / Down along its line-up) */
    Item it; memset(&it, 0, sizeof it); snprintf(it.type, sizeof it.type, "%s", p->type); snprintf(it.id, sizeof it.id, "%s", p->id); snprintf(it.name, sizeof it.name, "%s", p->title); snprintf(it.poster, sizeof it.poster, "%s", p->poster); snprintf(it.logo, sizeof it.logo, "%s", p->logo);
    char ty[16], pid[96], pv[96]; player_cast_ident(ty, sizeof ty, pid, sizeof pid, pv, sizeof pv); live_start(&it, NULL, 0, player_open() && live_type(ty)); return; } /* (a channel already on: switched in its player, as Up / Down) */
  Stream s; memset(&s, 0, sizeof s); snprintf(s.url, sizeof s.url, "%s", p->url); snprintf(s.name, sizeof s.name, "%s", p->title); snprintf(s.title, sizeof s.title, "%s", p->title);
  const char *type = *p->type ? p->type : "movie", *id = *p->id ? p->id : "cast"; char vid[SB_VID];
  if (!strcmp(type, "series") && p->season > 0) snprintf(vid, sizeof vid, "%s:%d:%d", id, p->season, p->episode); else snprintf(vid, sizeof vid, "%s", id);
  const char *urls[16], *langs[16]; for (int i = 0; i < p->nsubs && i < 16; i++) { urls[i] = p->subs[i].url; langs[i] = p->subs[i].lang; }
  player_next_subs(urls, langs, p->nsubs); player_next_art(p->title, p->poster, p->background, p->logo);
  { const char *h = strstr(p->url, "://"); h = h ? h + 3 : ""; /* a file the phone serves itself (its downloads): an address on this network, said in the player */
    int lan = !strncmp(h, "192.168.", 8) || !strncmp(h, "10.", 3) || !strncmp(h, "169.254.", 8) || (!strncmp(h, "172.", 4) && atoi(h + 4) >= 16 && atoi(h + 4) <= 31);
    player_next_src(lan ? T("Downloaded on your phone") : "", lan); }
  if (p->pv && *p->pv) { char *k = malloc(SB_ID + SB_VID + 4); if (k) { snprintf(k, SB_ID + SB_VID + 4, "%s|%s", id, vid); net_get_timeout(p->pv, 20000, on_pv, k); } } /* the phone's seek previews for its download: taken, never made here by reading the film over the Wi-Fi */
  player_play_at(&s, type, id, vid, p->pos); /* pos 0: where it was left, as a play on the TV */
}
/* the phone names a title and this TV finds its stream (its own best-stream choice, as with best stream on here): the
   title's pictures at once, "choosing" told to the phone while it searches, then it plays from pos (0: from the start) */
static void playbest_now(const CastPlay *p) {
  app_activity(); app_overlay_close(); /* (the first start's guide open: it stayed over the film, which played unseen behind it) */
  snprintf(castTitle, sizeof castTitle, "%s", p->title);
  const char *type = *p->type ? p->type : "movie", *id = p->id; char vid[SB_VID];
  if (*p->vid) snprintf(vid, sizeof vid, "%s", p->vid); else if (!strcmp(type, "series") && p->season > 0) snprintf(vid, sizeof vid, "%s:%d:%d", id, p->season, p->episode); else snprintf(vid, sizeof vid, "%s", id);
  player_next_subs(NULL, NULL, 0); player_next_art(p->title, p->poster, p->background, p->logo);
  player_cast_best(type, id, vid, p->pos);
}
/* ---- a cast plays as the caster (profiles): a play naming another profile than the one using the TV switches to it
   for that play only, and the TV is back on its own when the player closes ---- */
typedef struct { CastPlay p; CastSub subs[16]; char *str[11 + 32]; int n; } PlayCopy;
static char *dup_s(PlayCopy *c, const char *v) { char *x = strdup(v ? v : ""); if (x && c->n < (int)(sizeof c->str / sizeof *c->str)) c->str[c->n++] = x; return x ? x : (char *)""; }
static void copy_play(PlayCopy *c, const CastPlay *p) { memset(c, 0, sizeof *c); c->p = *p;
  c->p.url = dup_s(c, p->url); c->p.title = dup_s(c, p->title); c->p.type = dup_s(c, p->type); c->p.id = dup_s(c, p->id); c->p.vid = dup_s(c, p->vid); c->p.poster = dup_s(c, p->poster); c->p.background = dup_s(c, p->background); c->p.logo = dup_s(c, p->logo); c->p.profile = dup_s(c, p->profile); c->p.pv = dup_s(c, p->pv);
  for (int i = 0; i < p->nsubs && i < 16; i++) { c->subs[i].url = dup_s(c, p->subs[i].url); c->subs[i].lang = dup_s(c, p->subs[i].lang); } c->p.subs = c->subs; c->p.nsubs = p->nsubs < 16 ? p->nsubs : 16; }
static void free_play(PlayCopy *c) { for (int i = 0; i < c->n; i++) free(c->str[i]); memset(c, 0, sizeof *c); }
static struct { int stage, best, asked, picking, sawOpen; char who[12], back[12]; double at; PlayCopy cp; } CA; /* stage 1: switching to the caster, 2: their play on */
static int as_caster(const CastPlay *p, int best) {
  const char *who = p->profile ? p->profile : ""; if (!*who || !profiles_on() || strlen(who) > 10) return 0;
  if (!profiles_get(who)) { /* (not in the list yet: made from the message, never recorded under someone else) */
    cJSON *l = cJSON_CreateArray(), *r = cJSON_CreateObject(); cJSON_AddStringToObject(r, "id", who); cJSON_AddStringToObject(r, "name", ""); cJSON *f = cJSON_AddObjectToObject(r, "face"); cJSON_AddNumberToObject(f, "s", 1); cJSON_AddNumberToObject(f, "p", 0);
    cJSON_AddNumberToObject(r, "r", 0); cJSON_AddStringToObject(r, "by", ""); cJSON_AddItemToArray(l, r); profiles_merge(l); cJSON_Delete(l); }
  const Profile *pp = profiles_get(who); if (!pp || pp->del) return 0;
  if (!strcmp(who, profiles_active()) && CA.stage == 0) return 0; /* (the TV's own: as today) */
  if (CA.stage == 0) { snprintf(CA.back, sizeof CA.back, "%s", profiles_active()); CA.picking = whos_is_open(); } /* (a session already on as a caster: the TV still goes back to its own) */
  free_play(&CA.cp); copy_play(&CA.cp, p); CA.best = best; CA.stage = 1; CA.asked = 0; CA.sawOpen = 0; CA.at = app_now(); snprintf(CA.who, sizeof CA.who, "%s", who);
  app_activity(); app_overlay_close(); if (player_open()) player_cast(4, 0);
  fprintf(stderr, "[cast] plays as %s\n", who); return 1; }
static void on_pswitch(const char *id, const char *phone) { app_activity(); if (!sb_signed_in() || SCR == SCR_LOGIN) return; if (CA.stage) { CA.back[0] = 0; CA.picking = 0; } whos_remote_switch(id, phone); } /* (during a cast play: the TV no longer goes back to who it was before when the film closes, the phone's new person comes instead) */ /* (the phone took a locked one's code already) */
static void on_play(const CastPlay *p) { app_activity(); if (!as_caster(p, 0)) play_now(p); }
static void on_playbest(const CastPlay *p) { app_activity(); if (!as_caster(p, 1)) playbest_now(p); }
int castlink_as_caster(void) { return CA.stage != 0; }
static void caster_tick(void) {
  if (CA.stage == 1) { if (player_open() || profiles_switching()) return;
    if (strcmp(profiles_active(), CA.who)) { if (!CA.asked) { CA.asked = 1; if (profiles_use(CA.who)) return; } else if (app_now() - CA.at < 10) return; } /* (refused or not done: it plays as it is) */
    CA.stage = 2; CA.at = app_now(); if (strcmp(CA.who, CA.back) && !CA.picking) whos_cast_badge(CA.who); /* (someone else's TV: the room sees whose session it is) */
    if (CA.best) playbest_now(&CA.cp.p); else play_now(&CA.cp.p); return; }
  if (CA.stage == 2) { if (player_open()) { CA.sawOpen = 1; return; } if (!CA.sawOpen && app_now() - CA.at < 30) return;
    CA.stage = 0; free_play(&CA.cp);
    if (CA.picking) { whos_open_on(CA.who); return; } /* (nobody had chosen: Who's watching, the caster in focus) */
    if (CA.back[0] && strcmp(CA.back, profiles_active()) && profiles_get(CA.back) && !profiles_get(CA.back)->del) profiles_use(CA.back); else if (CA.back[0] && strcmp(CA.back, profiles_active())) profiles_use(PROF_MAIN);
    fprintf(stderr, "[cast] the caster's session ended: the TV back on its own\n"); } }

/* ---- profiles over the link (core/profsync.c): merged, answered only with what the phone lacks ---- */
static cJSON *pendingProf; /* a "profiles" come while signing in: taken once signed in */
static int metasSent; /* this TV's libraries told once a connection (a phone connecting: again) */
static int lib_busy(const char *id) { return player_open() && strcmp(id, profiles_active()) != 0; } /* (never another's file loaded over a playing session) */
static cJSON *on_prof(const char *t, const cJSON *m) {
  if (!sb_signed_in() || SCR == SCR_LOGIN) { if (!strcmp(t, "profiles")) { cJSON_Delete(pendingProf); pendingProf = cJSON_Duplicate(m, 1); } return NULL; }
  cJSON *out = cJSON_CreateArray(); const char *id = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(m, "id")) ? cJSON_GetObjectItemCaseSensitive(m, "id")->valuestring : "";
  if (!strcmp(t, "profiles")) { int rep = 0, ch = profsync_take(m, &rep); if (ch < 0) { cJSON_Delete(out); return NULL; }
    if (ch > 0) whos_person_refresh(); /* (the one in use may have new preferences: language, accent, boards) */
    if (rep) { cJSON *mm = profsync_message(); if (mm) cJSON_AddItemToArray(out, mm); }
    if (!metasSent || ch > 0) for (int i = 1; i < profiles_count(); i++) { const char *pid = profiles_at(i)->id; if (lib_busy(pid)) continue; cJSON *meta = profsync_plib_meta(pid); if (meta) cJSON_AddItemToArray(out, meta); }
    if (!metasSent || ch > 0) for (int i = 0; i < profiles_count(); i++) { const char *pid = profiles_at(i)->id; if (lib_busy(pid) && strcmp(pid, PROF_MAIN)) continue; cJSON *sm = profsync_set_meta(pid); if (sm) cJSON_AddItemToArray(out, sm); } /* (each person's dismissals and per-show choices, main's too) */
    metasSent = 1; } /* (each extra profile's library: the phone answers with what it has newer) */
  else if (!strcmp(t, "plib")) { if (!lib_busy(id)) { cJSON *it = profsync_plib_items(id, cJSON_GetObjectItemCaseSensitive(m, "meta")); if (it) cJSON_AddItemToArray(out, it); } }
  else if (!strcmp(t, "plibitems") && !lib_busy(id)) { const cJSON *items = cJSON_GetObjectItemCaseSensitive(m, "items"); int n = profsync_plib_take(id, items);
    if (n && !strcmp(id, profiles_active())) { lib_invalidate(); app_refresh_boards(); }
    if (cJSON_GetArraySize(items) >= 50) { cJSON *meta = profsync_plib_meta(id); if (meta) cJSON_AddItemToArray(out, meta); } } /* (a full step: the next ones asked for) */
  else if (!strcmp(t, "pset") && (!lib_busy(id) || !strcmp(id, PROF_MAIN))) { cJSON *it = profsync_set_items(id, cJSON_GetObjectItemCaseSensitive(m, "meta")); if (it) cJSON_AddItemToArray(out, it); }
  else if (!strcmp(t, "psetitems") && (!lib_busy(id) || !strcmp(id, PROF_MAIN))) { const cJSON *items = cJSON_GetObjectItemCaseSensitive(m, "items"); int n = profsync_set_take(id, items);
    if (n && !strcmp(id, profiles_active())) app_refresh_boards(); /* (once for the message: Continue Watching, Upcoming, Trakt's rows) */
    if (cJSON_GetArraySize(items) >= 200) { cJSON *sm = profsync_set_meta(id); if (sm) cJSON_AddItemToArray(out, sm); } }
  if (!cJSON_GetArraySize(out)) { cJSON_Delete(out); return NULL; } return out; }
static int on_trakt(void) { return scrobble_on(); }
static void on_cmd(int cmd, double pos) { static const char *N[] = { "", "pause", "resume", "seek", "stop", "playnow" }; if (cmd > 0 && cmd < 6) fprintf(stderr, "[cast] %s from the phone\n", N[cmd]); app_activity(); player_cast(cmd, pos); } /* (a phone's pause is activity: the screen saver never comes at once over it) */
static void on_track(const char *k, const char *id, int ms) { app_activity(); player_cast_track(k, id, ms); }
static int on_state(double *pos, double *dur, char *title, int cap) { int s = player_cast_state(pos, dur, title, cap); if (s && !title[0]) snprintf(title, (size_t)cap, "%s", castTitle); return s; } /* (no title known here: the phone's own) */
static void on_key(int k) { if (saver_on()) { app_activity(); return; } app_activity(); /* (the key that wakes it does nothing else, as the remote's) */
  if (k == CAST_K_HOME) { if (player_open()) player_cast(4, 0); else app_go(SCR_HOME, NULL, 1); return; }
  static const int M[] = { 0, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_OK, K_BACK, 0, K_PLAY, K_PAUSE };
  int ak = k > 0 && k < 10 ? M[k] : 0; if (!ak) return; app_key(ak, 1, 0); app_key(ak, 0, 0);
}
/* the phone's account: this TV follows it (signed out, or another user: signed in as the phone is, its addons and
   library brought down and Home made again, as a sign-in here); the same user, or a phone signed out: left as it is */
static void on_account(const char *ak, const char *userJson) { app_activity();
  if (!ak || !*ak) return; cJSON *u = cJSON_Parse(userJson ? userJson : ""); const cJSON *id = cJSON_GetObjectItemCaseSensitive(u, "_id");
  int same = sb_signed_in() && cJSON_IsString(id) && sb_user_id() && !strcmp(sb_user_id(), id->valuestring); cJSON_Delete(u);
  if (same || (sb_signed_in() && !strcmp(sb_auth_key(), ak))) return;
  app_overlay_close(); /* (the sign-in opens: nothing left over it) */
  fprintf(stderr, "[cast] account from the phone: %s\n", sb_signed_in() ? "another user" : "signing in");
  if (player_open()) player_cast(4, 0);
  if (sb_signed_in()) { sb_forget_local(); board_invalidate(); }
  toast(T("Signing in with your phone\xe2\x80\x99s account"), 2500, NULL);
  extern void login_finish(const char *); if (SCR != SCR_LOGIN) app_go(SCR_LOGIN, NULL, 1); login_finish(ak); /* the sign-in's own loading, then Home */
}
static void on_pref(const char *k, const char *v) { app_activity(); static double saidAt = -10;
  if (profiles_on() && !profiles_is_main() && store_is_person_key(k)) { store_root_set(k, v); return; } /* (a phone's settings are main's: never whichever extra profile is in use) */
  if (settings_apply_pref(k, v) && !player_open() && app_now() - saidAt > 3) { saidAt = app_now(); toast(T("Settings updated from your phone"), 2000, NULL); } } /* (once for a phone's settings sent together: each one changed had its own toast, nine at a connect) */ /* (one short notice, no key cap before it; none while a title plays: the change shows itself, the subtitles moving or changing) */
static void on_pairing(const char *code) { snprintf(codeNow, sizeof codeNow, "%s", code); }
static void on_connected(int n) { static int was; if (n > was) app_activity(); /* (a phone connecting, nothing more: the screensaver goes, its toast says why) */ if (n > was) metasSent = 0; if (n > was && !player_open()) btr_cast_hold(20); /* a phone just connected: its play comes next, no trailer flashes before it */ if (!player_open()) { if (n > was) toast(T("Phone connected"), 2500, NULL); else if (n < was && !n) toast(T("Phone disconnected"), 2500, NULL); } /* (during a film, nothing: a phone put away or locked closes its connection, and that is normal use) */ was = n; }

void castlink_start(void) {
  static CastHooks h; const char *dn = plat_device_name();
  h.plat = strstr(dn, "webOS") ? "webos" : strstr(dn, "Android") ? "androidtv" : strstr(dn, "Tizen") ? "tizen" : "mac"; h.ver = update_current(); h.name = tv_name;
  h.pswitch = on_pswitch; h.get = store_get; h.set = store_set; h.play = on_play; h.playbest = on_playbest; h.cmd = on_cmd; h.key = on_key; h.state = on_state; h.ident = player_cast_ident; h.info = player_cast_info; h.chips = player_cast_chips; h.p2p = player_p2p_line; h.sync = player_cast_sync; h.pairing = on_pairing; h.prof = on_prof; h.trakt = on_trakt; h.connected = on_connected; h.account = on_account; h.pref = on_pref; h.tracks = player_cast_tracks; h.track = on_track; h.previews = player_cast_previews;
  live_fail_hook = on_live_fail;
  cast_start(&h);
}
void castlink_tick(float dt) { cast_tick(); caster_tick();
  if (pendingProf && sb_signed_in() && SCR != SCR_LOGIN) { int rep = 0; if (profsync_take(pendingProf, &rep) > 0) whos_person_refresh(); cJSON_Delete(pendingProf); pendingProf = NULL; } tween_to(&codeA, codeNow[0] ? 1 : 0, 0.3f, EASE_CSS_EASE); tween_tick(&codeA, dt); }
/* the code to type on the phone: a glass pill at the top middle, over everything, while it is asked for */
void castlink_draw(void) {
  float a = codeA.v; if (a <= 0.004f) return; static char shown[8]; if (codeNow[0]) snprintf(shown, sizeof shown, "%s", codeNow);
  const char *msg = T("A phone wants to connect"), *sub = T("Only phones that enter this code can control the TV, on your home network"); /* (plain WebSocket on the LAN: the code is what protects it) */
  float tw = text_width(msg, 26, 600, 0), cw = text_width(shown, 40, 800, 8), w = 44 + tw + 30 + cw + 44, h = 84, x = SB_W / 2 - w / 2, y = 120 - 16 * (1 - a);
  gfx_opacity_push(a); lglass_light(0); lglass_shell(x, y, w, h, h / 2, RGBA(14, 12, 22, 200), 1);
  text_draw(msg, x + 44, y + h / 2 - text_line_height(26) / 2.0f, 26, 600, WHITE_A(220), 0, 0, ALIGN_LEFT);
  text_draw(shown, x + 44 + tw + 30, y + h / 2 - text_line_height(40) / 2.0f, 40, 800, ACC2 | 0xff000000u, 8, 0, ALIGN_LEFT);
  text_draw(sub, SB_W / 2, y + h + 14, 21, 500, WHITE_A(190), 0, 0, ALIGN_CENTER);
  gfx_opacity_pop();
}
