/* Profiles through the account (part 6, shared core): a few hidden entries in the Stremio library carry the list of
   profiles, each person's preferences and each extra profile's library, so they reach every device the account is on.
   ON (the owner, 2026-11-18). SB_PROFSYNC=0 turns it off for development runs on a real account; no row in Settings.
   Sealed (the owner, 2026-11-19; core/sbx.h): an entry's id is 24 random-looking characters keyed to the account, its
   "name" the sealed payload at one of a few sizes, the rest a complete library item (type "other", removed, not
   temp, a full state). Names inside (never on the wire): "profiles", "prefs:<id>", "lib:<id>:<titleId>". Entries
   from before (plain "origin:<name>") are read once, merged, written sealed and emptied. A build without the secret
   neither reads nor writes any. A deleted profile's entries are written again empty (the account has no delete). If
   they vanish or do not open, each device goes on with its own copy and writes it back. */
#ifndef SB_PROFCARRY_H
#define SB_PROFCARRY_H
#include <stddef.h>
#include "cJSON.h"
int    profcarry_on(void);
int    profcarry_ours(const char *id);           /* one of the app's own entries (sealed for this account, or an old plain one) */
/* the codec: one library item carrying a payload under a name, and back (NULL: not sealed / not ours or empty; delete it) */
cJSON *carry_wrap(const char *name, const cJSON *payload, const char *mtimeIso);
cJSON *carry_unwrap(const cJSON *item, char *name, size_t cap);
/* the library sync's meta: one of ours and when it changed there (collected; fetched after the sync) */
void   profcarry_seen(const char *id, double mtimeMs);
void   profcarry_fetch(void);                    /* the newer ones asked for, then merged (core/profsync.c) */
void   profcarry_tick(void);                     /* each frame: the list and the preferences pushed 3 s after a change */
void   profcarry_lib_changed(const cJSON *item); /* an extra profile's library item changed: sent when main's would be (once a minute, pause, close, end) */
#endif
