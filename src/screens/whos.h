/* Who's watching? (core/profiles.h): the page of faces at start and from the top bar or Settings, its Manage mode,
   the lock's pad, a profile's editor, and the small strip of faces the top bar's face opens. Every signed-in account
   has one profile at least, and the page shows at every start, as Netflix does (Settings > Profiles > Ask at start
   turns it off). */
#ifndef SB_WHOS_H
#define SB_WHOS_H
void whos_init(void);                 /* once, after the store: what a switch starts again */
void whos_tick(void);                 /* each frame: the page at a cold start (when the account has profiles and asks) */
int  whos_start_done(void);          /* the start's own Who's watching settled (shown, or nothing to ask) */
void whos_open(int manage);           /* the page (Settings, the top bar's strip); manage: straight into Manage */
void whos_edit(const char *id);
void whos_lock_then(const char *id, void (*then)(void)); /* a locked profile's code first, then the action (Back: nothing) */
void whos_edit_from(const char *id, float x, float y, float d); /* the same, its face growing out of a face drawn there (Settings' card) */       /* a profile's editor (NULL: a new one) */
void whos_strip_open(void);           /* the top bar's quick switch */
int  whos_is_open(void);
int  whos_covers(void);               /* fully in: the page under it need not be drawn */
/* the face of the one in use, for the top bar: d across, centred on (cx, cy); focus 0..1 */
void whos_bar_face(float cx, float cy, float d, float focus);
void whos_bar_target(float *cx, float *cy, float *d); /* where the top bar draws it (the chosen face flies there) */
void whos_person_refresh(void);       /* the one in use has other preferences now (a switch, the phone's): language, accent, boards again */
void whos_remote_switch(const char *id, const char *phone); /* a paired phone switched person: the TV follows (its switch motion and a word); a film playing keeps its person, the switch comes when it closes */
void whos_open_on(const char *id);    /* the page with this face in focus (a cast that ended with nobody chosen) */
void whos_cast_badge(const char *id); /* whose session the player's film is (a cast as someone else): shown a few seconds */
void whos_player_badge(void);         /* drawn over the player, last */
#endif
