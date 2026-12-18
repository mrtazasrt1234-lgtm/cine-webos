/* Taste's moments (core/taste.c is its one user; the tests drive it): what this profile is likely to start right now.
   Each start it makes (watched past 10 minutes) is kept with its context; a small counting model (naive Bayes with
   smoothing) learns from them which kind of title it starts in which context, beginning from a fixed table of the
   situations most viewers are in. Pure work on data handed in: no store, no clock of its own. */
#ifndef SB_TASTECTX_H
#define SB_TASTECTX_H
#include <stddef.h>

/* the moments (the chips' order of preference is the table's, not this) */
enum { TM_KEEP, TM_NEWSERIES, TM_ELSE, TM_SURPRISE, TM_QUICK, TM_UNWIND, TM_FILMNIGHT, TM_FAMILY, TM_SHORT, TM_EASY, TM_N };
/* the context of a moment */
typedef struct {
  int hour, wday;          /* local time: 0-23, 0 Sunday .. 6 Saturday */
  int dev;                 /* 0 TV, 1 phone, 2 computer */
  int mobile;              /* on mobile data */
  float gapH;              /* hours since the last session ended (999 none) */
  int prevEnd;             /* what came just before: 0 nothing, 1 a film finished, 2 an episode finished, 3 dropped */
  int sitting;             /* episodes of one show this sitting */
  int multi;               /* several profiles chosen */
  int newEp;               /* a followed show has a new episode today */
  int showOn;              /* a show is in progress */
  float seriesDoneDays;    /* days since a series' last episode was watched (999 none) */
  int filmTonight;         /* a film was finished tonight */
  float browseMin;         /* minutes browsing without starting anything */
  int family;              /* this profile watches family titles */
  int prevKind;            /* what it started last (within a day): 0 nothing, 1 a series, 2 a film */
} TcCtx;
/* a start kept: its context and what kind of title it was (a moment as a label, see tc_label) */
typedef struct { double t; TcCtx c; int label; char id[16]; int genre; } TcStart;

int  tc_label(int series, int runtime, int continued, int firstEp, int rewatch, int familyGenre);
int  tc_table(const TcCtx *c);           /* the starting guess: revision 6's table, first match wins */
/* the model's chance of each moment in this context (p[TM_N], summing to 1), from the starts before (n of them) */
void tc_predict(const TcStart *s, int n, const TcCtx *c, float *p);
int  tc_moment(const TcStart *s, int n, const TcCtx *c, float *p); /* the moment chosen: the most likely one that applies */
int  tc_chips(const TcCtx *c, int chosen, int *out, int max);     /* the chips shown, at most six, the chosen one first */
/* how well a title fits a moment (0..1): its kind, length, genres */
float tc_fit(int moment, int series, int runtime, const unsigned short *gen, int ng, int rewatch, int continued);
/* the row for a moment: taste first, what fits now lifts it (the moment chosen most); items reordered in place */
typedef struct { float score; int series, runtime, continued, rewatch, idx; unsigned short gen[6]; int ng; } TcItem;
void tc_order(TcItem *it, int n, const float *p, int moment);
/* a specific call: 1 when one pattern holds (70 % of at least 5 similar moments); *kind and *which (a title id or a genre) */
enum { TC_CALL_NONE, TC_CALL_NIGHT, TC_CALL_GENRE };
int  tc_pattern(const TcStart *s, int n, const TcCtx *c, int *kind, char *which, size_t cap, int *genre);
/* resting: a pick shown on a new day (first: when its 14 days began, days: the days it showed on, last: when it last
   showed, sleep: until when it rests); shown on 5 days over 14 and never opened, it sleeps 90 days. 1 when it sleeps now */
typedef struct { double first, last, sleep; int days, opened; } TcRest;
int tc_rest_shown(TcRest *r, double now);
int tc_rest_asleep(const TcRest *r, double now);
#endif
