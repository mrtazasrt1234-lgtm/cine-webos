/* core/picsubs.c on made-up timelines of packets (no film, no reader): what shows when, the chain from an epoch
   start, ends (own, codec's, the next packet's), seeks and track changes (nothing from before ever shown), three bad
   packets in a row giving up, the size cap, and many changes in a row (no picture left behind). */
#include "fixtures.h"
#include "core/picsubs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
/* the reader's side, as the engine sees it */
void mkv_retain(MkvSession *s) { (void)s; } void mkv_release(MkvSession *s) { (void)s; }
int mkv_pic_at(MkvSession *s, int n, double t, MkvPic *out, int max, double *next, unsigned *ser) { (void)s; (void)n; (void)t; (void)out; (void)max; *next = -1; *ser = 0; return 0; }
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
typedef struct { double s, e; Buf b; } Pk;
typedef struct { Pk p[64]; int n; } Line;
static int src(void *ud, double t, MkvPic *out, int max, double *next, unsigned *ser) { Line *L = ud; int last = -1; for (int i = 0; i < L->n; i++) if (L->p[i].s <= t) last = i;
  *next = last + 1 < L->n ? L->p[last + 1].s : -1; *ser = last >= 0 ? (unsigned)last + 1 : 0; if (!out || last < 0) return 0;
  int from = last - (max - 1); if (from < 0) from = 0; int k = 0; for (int i = from; i <= last; i++) { MkvPic *o = &out[k++]; o->len = (long)L->p[i].b.n; o->d = malloc(o->len); memcpy(o->d, L->p[i].b.b, o->len); o->s = L->p[i].s; o->e = L->p[i].e; o->ser = (unsigned)i + 1; } return k; }
static double ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }
/* the main thread's frames at t until the picture is what's wanted (or 2 s): its rectangles' count, -1 none */
static int at(double t, int want) { double t0 = ms(); int n = -2; do { picsubs_tick(t); const PicFrame *f = picsubs_frame(t); n = f ? f->n : -1; if (n == want) return n; usleep(5000); } while (ms() - t0 < 2000); return n; }
static const PicFrame *fr(double t) { picsubs_tick(t); return picsubs_frame(t); }
static void add(Line *L, double s, double e) { L->p[L->n].s = s; L->p[L->n].e = e; memset(&L->p[L->n].b, 0, sizeof(Buf)); L->n++; }
static void clear_line(Line *L) { for (int i = 0; i < L->n; i++) buf_free(&L->p[i].b); L->n = 0; }
int main(void) {
  while (!picsubs_available()) usleep(10000);
  /* PGS: 1 s white (epoch), 3 s clear, 5 s red (epoch), 7 s a normal set showing the red object again (built on 5 s), 9 s clear */
  { static Line L; PgsObj w = { 0, 760, 900, 400, 60, 2 }, r = { 0, 100, 100, 300, 50, 1 };
    add(&L, 1, -1); pgs_set(&L.p[0].b, 1920, 1080, 0x80, &w, 1, 1); add(&L, 3, -1); pgs_set(&L.p[1].b, 1920, 1080, 0, NULL, 0, 0);
    add(&L, 5, -1); pgs_set(&L.p[2].b, 1920, 1080, 0x80, &r, 1, 1); add(&L, 7, -1); pgs_set(&L.p[3].b, 1920, 1080, 0, &r, 1, 0); add(&L, 9, -1); pgs_set(&L.p[4].b, 1920, 1080, 0, NULL, 0, 0);
    picsubs_open_src(src, &L, "S_HDMV/PGS", NULL, 0);
    CHECK(at(0.5, -1) == -1, "PGS: nothing before the first set");
    CHECK(at(1.5, 1) == 1, "PGS: the white block at 1.5 s"); { const PicFrame *f = fr(1.5); CHECK(f && f->r[0].w == 400 && f->s == 1 && f->e == 3, "PGS: shown 1..3 s, its end the next set (%.2f..%.2f)", f ? f->s : -1, f ? f->e : -1); }
    CHECK(at(2.9, 1) == 1, "PGS: still at 2.9 s"); CHECK(at(3.2, -1) == -1, "PGS: cleared at 3 s");
    CHECK(at(5.5, 1) == 1, "PGS: the red block at 5.5 s"); { const PicFrame *f = fr(5.5); CHECK(f && f->r[0].w == 300 && f->r[0].x == 100, "PGS: red's place"); }
    CHECK(at(7.5, 1) == 1, "PGS: at 7.5 s the normal set shows the epoch's object (decoded from 5 s)"); CHECK(at(9.5, -1) == -1, "PGS: cleared at 9 s");
    /* a seek back from 7.5 into the white: the red (an older generation) never shows, then the white */
    CHECK(at(7.5, 1) == 1, "PGS: back at 7.5 s");
    { picsubs_tick(1.2); const PicFrame *f = picsubs_frame(1.2); CHECK(!f || f->r[0].w == 400, "PGS: right after a seek nothing from before shows (%d)", f ? f->r[0].w : -1); }
    CHECK(at(1.2, 1) == 1 && fr(1.2) && fr(1.2)->r[0].w == 400, "PGS: after the seek, the white");
    /* the same set alone (no epoch before it in what the reader kept): nothing, never a wrong picture */
    { static Line L2; add(&L2, 7, -1); pgs_set(&L2.p[0].b, 1920, 1080, 0, &r, 1, 0); picsubs_open_src(src, &L2, "S_HDMV/PGS", NULL, 0); CHECK(at(7.5, -1) == -1, "PGS: a normal set without its epoch start shows nothing"); picsubs_close(); clear_line(&L2); }
    picsubs_close(); clear_line(&L); }
  /* VobSub: 2 s, its own stop after 1.5 s; the next at 10 s */
  { static Line L; const char *idx = vob_idx(); add(&L, 2, -1); vob_packet(&L.p[0].b, 260, 500, 200, 40, 1500); add(&L, 10, -1); vob_packet(&L.p[1].b, 260, 500, 200, 40, 1500);
    picsubs_open_src(src, &L, "S_VOBSUB", (const unsigned char *)idx, (long)strlen(idx));
    CHECK(at(2.5, 1) == 1, "VobSub: shown at 2.5 s"); { const PicFrame *f = fr(2.5); CHECK(f && f->e > 3.48 && f->e < 3.51 && f->cw == 720, "VobSub: its own end 3.5 s, to the codec's 1/90 x 1024 ms tick (%.3f)", f ? f->e : -1); }
    CHECK(at(3.6, -1) == -1, "VobSub: gone at 3.6 s (before the next at 10)");
    /* the file's block duration wins over the codec's stop when shorter */
    L.p[0].e = 2.8; picsubs_reset(); CHECK(at(2.5, 1) == 1, "VobSub: again after a reset"); { const PicFrame *f = fr(2.5); CHECK(f && f->e > 2.79 && f->e < 2.81, "VobSub: the block's own end 2.8 s (%.3f)", f ? f->e : -1); }
    picsubs_close(); clear_line(&L); }
  /* DVB: 1 s (time-out 5 s), a clear at 4 s; then without the clear: gone at 6 s */
  { static Line L; add(&L, 1, -1); dvb_set(&L.p[0].b, 310, 500, 100, 20, 2, 5, 1, 0); add(&L, 4, -1); dvb_set(&L.p[1].b, 0, 0, 0, 0, 0, 5, 0, 1);
    picsubs_open_src(src, &L, "S_DVBSUB", DVB_EXTRA, 5);
    CHECK(at(2, 1) == 1, "DVB: shown at 2 s"); CHECK(at(4.5, -1) == -1, "DVB: cleared at 4 s");
    picsubs_close(); clear_line(&L);
    add(&L, 1, -1); dvb_set(&L.p[0].b, 310, 500, 100, 20, 2, 5, 1, 0); picsubs_open_src(src, &L, "S_DVBSUB", DVB_EXTRA, 5);
    CHECK(at(5.9, 1) == 1, "DVB: still at 5.9 s"); CHECK(at(6.1, -1) == -1, "DVB: its time-out ends it at 6 s"); picsubs_close(); clear_line(&L); }
  /* a track change: the old track's picture never shows on the new one */
  { static Line A, B; PgsObj w = { 0, 760, 900, 400, 60, 2 }; add(&A, 1, -1); pgs_set(&A.p[0].b, 1920, 1080, 0x80, &w, 1, 1); add(&B, 50, -1); pgs_set(&B.p[0].b, 1920, 1080, 0x80, &w, 1, 1);
    picsubs_open_src(src, &A, "S_HDMV/PGS", NULL, 0); CHECK(at(2, 1) == 1, "switch: track A shows");
    picsubs_open_src(src, &B, "S_HDMV/PGS", NULL, 0); { picsubs_tick(2); CHECK(picsubs_frame(2) == NULL, "switch: track B shows nothing of A's"); } CHECK(at(2, -1) == -1, "switch: and still nothing (B starts at 50 s)");
    picsubs_close(); clear_line(&A); clear_line(&B); }
  /* three bad packets in a row: the track gives up, said once */
  { static Line L; for (int i = 0; i < 4; i++) { add(&L, 1 + i, -1); Buf *b = &L.p[i].b; for (int k = 0; k < 40; k++) buf_u8(b, 0x16); buf_u16(b, 0xFFFF); }
    picsubs_open_src(src, &L, "S_HDMV/PGS", NULL, 0); int gave = 0; for (int i = 0; i < 4 && !gave; i++) { double t0 = ms(); while (ms() - t0 < 600 && !gave) { fr(1.5 + i); gave = picsubs_failed(); usleep(5000); } }
    CHECK(gave, "bad packets: the track gives up after three"); CHECK(!picsubs_failed(), "bad packets: said once"); picsubs_close(); clear_line(&L); }
  /* the size cap: a 14 MB picture is not shown */
  { static Line L; PgsObj big = { 0, 0, 0, 3600, 1000, 2 }; add(&L, 1, -1); pgs_set(&L.p[0].b, 3840, 2160, 0x80, &big, 1, 1);
    picsubs_open_src(src, &L, "S_HDMV/PGS", NULL, 0); CHECK(at(1.5, -1) == -1, "cap: a 14 MB picture refused, nothing shown"); picsubs_close(); clear_line(&L); }
  /* many changes in a row (a scrub): one picture at a time, the last one right */
  { static Line L; PgsObj w = { 0, 760, 900, 400, 60, 2 }, r = { 0, 100, 100, 300, 50, 1 };
    for (int i = 0; i < 60; i++) { add(&L, 1 + i, -1); pgs_set(&L.p[i].b, 1920, 1080, 0x80, i % 2 ? &r : &w, 1, 1); }
    picsubs_open_src(src, &L, "S_HDMV/PGS", NULL, 0); for (int k = 0; k < 400; k++) { double t = 1 + (k * 37 % 59) + 0.5; fr(t); }
    CHECK(at(30.5, 1) == 1 && fr(30.5)->r[0].w == 300, "scrub: after 400 jumps the picture at 30.5 s is set 30's (red)"); picsubs_close(); clear_line(&L); }
  printf(fails ? "picsubs engine: %d of %d checks FAILED\n" : "picsubs engine: all ok (%d checks)\n", fails ? fails : checks, checks); return fails != 0; }
