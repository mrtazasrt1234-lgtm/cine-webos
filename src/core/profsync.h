/* The profiles' exchange (shared core, every platform takes it as it is): what travels between devices about profiles
   and how it is taken. The phone link uses it now (core/cast.c, its "profiles", "plib" and "plibitems" messages); the
   account carrier (part 6, off) will hand what it reads to the same merge.
   - A person's preferences travel as a bundle: { "v":1, "k":{ key:[value, r, by] }, "aspect":{ titleId:[value, r, by] } }.
     Each value has its own revision: the higher r wins, equal r the greater by. Device settings never travel.
     enableNextVideo and enableDefaultAudioTrack are not sent: each side works them out.
   - Revisions are kept in the account's list of profiles (every signed-in account has one); a value with none is r 0.
   - Applying the same message twice changes nothing, and the order things come in does not matter.
   - Taking a message never changes who is using this device (only a deletion of the one in use lands on main).
   - An extra profile's library: { "t":"plib", "id", "meta":[[titleId, mtime]...] } both ways, then { "t":"plibitems",
     "id", "items":[...] } for what the other side has older or lacks, 50 at a time, newest first; the newer _mtime wins.
     Never main's (the account's library syncs itself); never an "origin:" id. */
#ifndef SB_PROFSYNC_H
#define SB_PROFSYNC_H
#include "cJSON.h"

void   profsync_init(void);
unsigned profsync_serial(void);                            /* changes whenever something that travels changed here (cheap: the carrier's trigger) */                                /* once, after the store: revisions kept for local changes */
cJSON *profsync_bundle(const char *id);                    /* a profile's preferences (main's too), with their revisions */
int    profsync_merge_bundle(const char *id, const cJSON *b, int *mineNewer); /* how many values changed here; *mineNewer set when this side holds something the bundle lacks or has older */
cJSON *profsync_message(void);                             /* {"t":"profiles","v":1,"list","prefs","active"}; NULL with one profile */
/* a "profiles" message taken: the list merged, then each bundle; *reply: 1 when this side now holds something the
   sender lacks (answer with profsync_message), 0 when it learnt nothing new to tell (no answer: no ping-pong).
   Returns how many things changed here; -1 refused (this device has no profiles and the message brings no second one) */
int    profsync_take(const cJSON *msg, int *reply);

int    profsync_lib_ok(const char *id);                    /* an extra profile of this account, not deleted */
cJSON *profsync_plib_meta(const char *id);                 /* {"t":"plib","id","meta"} (NULL: not an extra profile) */
cJSON *profsync_plib_items(const char *id, const cJSON *remoteMeta); /* {"t":"plibitems",...}: up to 50 the other side has older or lacks, newest first; NULL none */
int    profsync_plib_take(const char *id, const cJSON *items); /* the newer of each kept; how many changed */
/* a person's sets, entry by entry: the dismissals (cwHide, upHide, twHide, twPbDrop) and the per-show choices
   (showPrefs). {"t":"pset","id","meta":[["<set>\t<key>", r, by]]} both ways (tombstones included), then
   {"t":"psetitems","id","items":[["<set>\t<key>", data or null (taken away), r, by]]}, 200 at a time */
cJSON *profsync_set_meta(const char *id);
cJSON *profsync_set_items(const char *id, const cJSON *remoteMeta); /* NULL: nothing the other side lacks */
int    profsync_set_take(const char *id, const cJSON *items);       /* how many entries changed here */
#endif
