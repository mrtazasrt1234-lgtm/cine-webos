/* Taste's engine (core/taste.c is its one user; the tests drive it on fixed histories): the graph of titles TMDB's
   "recommended with" lists make, the walk that keeps returning to what a profile loves, and the picks. Pure work on
   data handed in: no store, no screen, no clock of its own; the network only through the fetch it is given (a worker
   thread: it may block). */
#ifndef SB_TASTEGRAPH_H
#define SB_TASTEGRAPH_H
#include "cJSON.h"
#include "core/taste.h"

/* a node: a film (code tmdb*2) or a series (tmdb*2+1); a stub knows what a list said of it, an expanded one its own
   facts (IMDb id, keywords, its own list) */
#define TG_KW 12
#define TG_REC 20
typedef struct {
  int code; char imdb[16], lang[4], rel[12]; char *name, *poster, *back, *ov;
  float vote, pop; int votes, coll; short year, runtime; unsigned short gen[6]; unsigned char ng, nkw, nrec, expanded;
  int kw[TG_KW], rec[TG_REC]; double at, used; /* at: expanded then; used: last needed (the file keeps the most used) */
} TgNode;
typedef struct { char imdb[16]; int code; } TgFind;
typedef struct { TgNode *n; int nn, cap; int *ix; int icap; TgFind *f; int nf, fcap; } TgGraph;

/* a fetch: a TMDB path ("/movie/603?append_to_response=...") answered as JSON (the caller frees it), NULL: no answer */
typedef cJSON *(*TgFetch)(const char *path, void *ud);

typedef struct {
  const TasteSeed *seeds; int nseeds;            /* the profile's signals per title (w signed), newest first or not: sorted here */
  const char (*excl)[16]; int nexcl;             /* never picked: watched, being watched, in the library, Not for me, resting */
  const TasteSeed *quiet; int nquiet;            /* the quiet signals (w in -1..1) */
  char langs[8][4]; int nlangs;                  /* the profile's audio and subtitle languages (ISO 639-1) */
  float prefMin;                                 /* how long this profile watches at this hour (0 unknown) */
  int month, mday;                               /* today (seasons of the year) */
  double now;                                    /* seconds (time()): facts older than 30 days are asked again */
  int seedsMax, rerank, factsMax, atOnce;        /* the device's budgets (taste.c reads them at run time) */
  int extras;                                    /* also Because you watched, Hidden gems, New for you */
  const int *only; int nonly;                    /* the tests: only these may be picked (what that method itself reached), NULL any */
  const int *recent; int nrecent;                /* new films and series airing now: candidates even where the walk does not reach (tg_recent) */
  const char (*xid)[16]; const int *xcode; int nx; /* Trakt's related titles of loved ones (when linked): the title's IMDb id, a related code (tmdb*2 + series) */
  const int *awW; int nawW; const int *awN; int nawN; /* award winners and nominees (assets/awards.json: IMDb numbers, sorted) */
  float appetite;                                /* (made by the build) how much this profile starts what is new: its titles started within half a year of coming out, 0..1 */
} TgInput;
typedef struct { int code; float score; } TgPick;
typedef struct {
  TgPick p[120]; int n;                          /* For you, best first (variety applied) */
  TgPick lst[4][40]; int nl[4];                  /* Because 1, Because 2, Hidden gems, New for you */
  int because[2];                                /* the seeds' codes of the two Because rows (0 none) */
  int cold, requests, seeds, positive;
} TgOut;

void     tg_init(TgGraph *g);
void     tg_free(TgGraph *g);
TgNode  *tg_get(TgGraph *g, int code);
int      tg_find(const TgGraph *g, const char *imdb);  /* the code an IMDb id maps to (0 unknown) */
void     tg_load(TgGraph *g, const cJSON *j);
cJSON   *tg_save(TgGraph *g, int factsMax);             /* the most used facts kept, the stubs they point to */
int      tg_take_details(TgGraph *g, int code, const cJSON *d, double now); /* a details answer (with recommendations, keywords, external_ids) into the graph */
/* the whole build; stop: set by another thread to end it early (what is known is kept). 0 when nothing came of it */
int      tg_build(TgGraph *g, const TgInput *in, TgFetch fetch, void *ud, TgOut *out, volatile int *stop);
int      tg_build_baseline(TgGraph *g, const TgInput *in, TgFetch fetch, void *ud, TgOut *out, volatile int *stop); /* the fork-style baseline (the tests): a one-hop tally, then the same facts re-rank */
/* Similar: from one node (and a second for a blend); codes best first */
int      tg_similar(TgGraph *g, int code, int code2, const TgInput *in, TgFetch fetch, void *ud, TgPick *out, int max, volatile int *stop);
/* the candidates a method reaches before the facts re-rank: ours the walk's best (rerank of them), the baseline its
   one-hop tally's best 200; expanded or not. How many */
int      tg_frontier(TgGraph *g, const TgInput *in, int ours, int *out, int max);
int      tg_expand(TgGraph *g, const int *codes, int n, const TgInput *in, TgFetch fetch, void *ud, volatile int *stop); /* their facts asked (cached ones cost nothing); how many requests */
/* what is new: films out in the last five months, series airing in the last two (TMDB's discover, the most popular first), up to 80 codes, their facts asked */
int      tg_recent(TgGraph *g, const TgInput *in, TgFetch fetch, void *ud, int *out, int max, int *requests, volatile int *stop);
int      tg_resolve(TgGraph *g, const TasteSeed *s, int n, TgFetch fetch, void *ud, volatile int *stop);
/* the row for a moment: the first max picks ordered by taste and how well each fits what is likely now (p: the
   moments' chances, tastectx.h); continued: the shows in progress (codes), first when the moment is Keep watching */
void     tg_row_order(TgGraph *g, TgPick *p, int n, const float *mom, int moment, const int *continued, int ncont);
const char *tg_genre_name(int id);                      /* TMDB's genre in English (its id), "" unknown */
#endif
