/* Taste: this profile's marks (Love / Like / Not for me), the quiet signals only this app sees, the moments, and the
   picks made from them on the device (shared core, every platform takes it as it is). No server, no account of its
   own: TMDB's "recommended with" lists form a graph of titles, and the picks come from a walk on it that keeps
   returning to what this profile loves (core/tastegraph.c); what it marks Not for me pushes its neighbourhood down. A
   small counting model learns what this profile starts in which moment (core/tastectx.c) and orders the row for now.
   - Marks: a person's set "tasteMarks" { titleId: {"m":3|2|1, "ty":type, "t":time} }; its starts "tasteStarts"; both
     synced entry by entry as the dismissals are (core/profsync.c), a removal as a tombstone.
   - Quiet signals ("tasteQuiet", this device only): a trailer seen to its end or left at once, a title page opened
     again and again without playing, a film left in its first minutes. Each is small and never enough alone.
   - The graph's facts (one file in the cache, shared by the profiles: facts are about titles) and each profile's picks
     (its own file, a day) never leave the device.
   Main thread only, never blocks: the build runs on a worker thread a while after Home settles, at most once a day,
   never while a film plays; its answers are taken on a later frame (taste_tick). Logs carry counts, never a title. */
#ifndef SB_TASTE_H
#define SB_TASTE_H
#include "core/stremio.h"

/* each part a build-time flag (no switch in Settings but the "plays here" check's own) */
#ifndef SB_TASTE_MARKS
#define SB_TASTE_MARKS 1    /* Love / Like / Not for me */
#endif
#ifndef SB_TASTE_ROW
#define SB_TASTE_ROW 1      /* Discover's "For you" row (and Home's, when added) */
#endif
#ifndef SB_TASTE_MORE
#define SB_TASTE_MORE 1     /* "More like this" from the graph (else Similar as before) */
#endif
#ifndef SB_TASTE_TRAKT
#define SB_TASTE_TRAKT 1    /* Trakt's related titles, when linked */
#endif
#ifndef SB_TASTE_FALLBACK
#define SB_TASTE_FALLBACK 1 /* picks unstarted for two weeks: the simpler ordering */
#endif

enum { TASTE_NONE = 0, TASTE_NO = 1, TASTE_LIKE = 2, TASTE_LOVE = 3 };
int  taste_mark(const char *id);                                  /* the mark of a title (TASTE_*) */
void taste_set_mark(const char *id, const char *type, int mark); /* TASTE_NONE takes it away */
int  taste_next_mark(int m);                                      /* the title page's cycle: none, Love, Like, Not for me, none */
const char *taste_mark_icon(int m);                               /* "tm_love", "tm_like", "tm_no", "tm_none" */
const char *taste_mark_name(int m);                               /* in the app's language ("Love"); none: "Rate" */
int  taste_hidden(const char *id);                                /* marked Not for me: out of every row and grid */
int  taste_hide_list(ItemList *l);                                /* those taken out of a list (kept in order); how many */
unsigned taste_version(void);                                     /* bumps when the marks, the picks or the moment change */

/* the quiet signals */
enum { TQ_TRAILER_END, TQ_TRAILER_QUIT, TQ_PAGE, TQ_ABANDON };
void taste_quiet(const char *id, const char *type, int kind);
/* playback: started (watched past 10 minutes: a start, with its context) and ended (how long, finished or not) */
void taste_started(const char *type, const char *id, const char *vid, int runtimeMin);
void taste_ended(const char *type, const char *id, const char *vid, double minutes, int finished);
int  taste_end_offer(const char *type, const char *id, int lastOfSeason); /* a film or a season's last episode ended: offer the marks (1), once per title */

/* the "For you" row and its pills: For you first (the app's own picks, ordered quietly by the time of day), then the
   moods this profile leans to, then More (every other mood its picks can fill: taste_moods_more). A mood changes the
   whole row to picks of that kind; one lit at a time. Moods only: no pill is about the time. */
enum { TMD_FORYOU, TMD_FUNNY, TMD_THRILL, TMD_FEELGOOD, TMD_DARK, TMD_MIND, TMD_ROMANCE, TMD_SCARY, TMD_TRUE, TMD_EPIC,
       TMD_ACTION, TMD_HEART, TMD_CRIME, TMD_SCIFI, TMD_ANIM, TMD_FAMILY, TMD_AWARD, TMD_SURPRISE, TMD_MORE, TMD_N };
#define TASTE_LINE_MOODS 5                                         /* moods in the line between For you and More */
typedef struct { int moment, chosen, chips[8], nchips; char line[200]; int call; } TasteMoment; /* moment: TMD_FORYOU; chips: For you, the moods, More */
void taste_moment(TasteMoment *m);                                /* the pills now (For you, up to five moods, More when it has any) */
void taste_pick_moment(int mood);                                 /* a pill taken (TMD_*; -1 or TMD_FORYOU: For you; TMD_MORE: ignored, the panel opens) */
int  taste_moods_more(int *out, int max);                         /* More's panel: the other moods with picks enough, best first; how many */
const char *taste_moment_name(int mood);                          /* in the app's language */
const char *taste_moment_icon(int mood);
int  taste_row(ItemList *out, int max);                           /* the row for the moment: how many (itemlist_clear) */
int  taste_ready(void);                                           /* 0 nothing yet (the first build on its way), 1 picks, 2 cold start */
void taste_row_shown(const Item *it, int place);                  /* resting (shown on 5 days over 14 and never opened: sleeps 90 days) and the fallback's count */
void taste_row_opened(const char *id);                            /* a pick opened from the row */

/* More like this: the graph walked from one title (its collection first, then what several paths reach), adjusted by
   the marks; the answer on a later frame */
typedef void (*TasteSimCb)(ItemList *l, void *ud);                /* l taken (itemlist_free); NULL: nothing (no key, no answer) */
void taste_similar(const char *type, const char *id, TasteSimCb cb, void *ud);


void taste_init(void);           /* after the store */
void taste_tick(int playing);    /* every frame: starts a build when it is time, takes finished answers */
/* the costs of the last build, for the logs and the proofs */
typedef struct { int requests, seeds, nodes, picks, tier, baseline; double seconds; } TasteStats;
void taste_stats(TasteStats *s);

typedef struct { char id[16]; char ty; float w; double t; } TasteSeed;  /* (the engine's input: tastegraph.h) */
#endif
