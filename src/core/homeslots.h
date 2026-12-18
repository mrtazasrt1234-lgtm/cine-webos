/* Home's rows in the person's order (homeLayout {"o": keys in order, "h": keys hidden}): the same rule on every face.
   Keys: cw (Continue Watching), up (Upcoming episodes), fy (For you: off until turned on), live (Live TV, when there are live catalogs), and c:<catalog
   key> (core/stremio.c: a stable hash of the addon's id, the catalog's type and id, never its position). A row not in
   the saved order (an addon installed since) goes just after the row it follows by default. Layouts saved with the old
   position keys (c:a<addon>_<catalog>) are read once in the new keys and saved again. */
#ifndef SB_HOMESLOTS_H
#define SB_HOMESLOTS_H
#include "core/stremio.h"
typedef struct { char key[80], title[96]; int kind, d, hidden; float rank; } HomeSlot; /* kind 0 cw, 1 up, 2 live, 3 a catalog (d: its index in defs), 4 For you (core/taste.h: hidden until turned on) */
int home_slots(HomeSlot *out, int max, const CatalogDef *defs, int nd, int band); /* band: the live row is there (its catalogs are not rows of their own) */
#endif
