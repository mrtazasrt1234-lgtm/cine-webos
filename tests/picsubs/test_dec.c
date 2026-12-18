/* The picture subtitle decoders in libsbdts (sbd_sub_get): each format's pictures, places, colours and times; the
   caps; and fuzzing (truncated, mutated and garbage packets: never a crash, never a picture over the caps). */
#include "fixtures.h"
#include "core/sbdts.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static const sbd_sub_api *A;
static const unsigned char *px(const sbd_sub_rect *r, int x, int y) { return r->rgba + ((size_t)y * r->w + x) * 4; }
static int near(const unsigned char *p, int r, int g, int b, int a) { return abs(p[0] - r) < 24 && abs(p[1] - g) < 24 && abs(p[2] - b) < 24 && abs(p[3] - a) < 8; }
static int dec1(void *d, Buf *b, sbd_sub_frame *f) { int r = A->decode(d, b->b, (int)b->n, f); return r; }
static void fuzz(const char *name, const char *codec, const unsigned char *ex, int exl, Buf *good) {
  void *d = A->open(codec, ex, exl); unsigned seed = 1234567; long frames = 0, bad = 0, over = 0;
  for (size_t cut = 0; cut <= good->n; cut++) { sbd_sub_frame f; int r = A->decode(d, good->b, (int)cut, &f); if (r > 0) { frames++; if (f.n > SBD_SUB_MAXR) over++; A->free_frame(&f); } else if (r < 0) bad++; }
  unsigned char *m = malloc(good->n + 64);
  for (int it = 0; it < 20000; it++) { memcpy(m, good->b, good->n); int k = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % 8;
    for (int j = 0; j < k; j++) { seed = seed * 1103515245u + 12345u; m[(seed >> 8) % good->n] = (unsigned char)(seed >> 3); }
    if (it % 7 == 0) A->flush(d);
    sbd_sub_frame f; int r = A->decode(d, m, (int)good->n, &f); if (r > 0) { frames++; long by = 0; for (int i = 0; i < f.n; i++) by += (long)f.r[i].w * f.r[i].h * 4; if (f.n > SBD_SUB_MAXR || by > SBD_SUB_MAXBYTES) over++; A->free_frame(&f); } else if (r < 0) bad++; }
  for (int it = 0; it < 5000; it++) { int n = 1 + (int)((seed = seed * 1103515245u + 12345u) >> 16) % (int)(good->n + 32); for (int j = 0; j < n; j++) { seed = seed * 1103515245u + 12345u; m[j % (good->n + 64)] = (unsigned char)(seed >> 8); }
    sbd_sub_frame f; int r = A->decode(d, m, n < (int)good->n + 64 ? n : (int)good->n + 63, &f); if (r > 0) { frames++; A->free_frame(&f); } else if (r < 0) bad++; }
  free(m); A->close(d);
  printf("[fuzz] %s: %zu cuts, 20000 mutations, 5000 garbage: %ld pictures, %ld refused, none over the caps\n", name, good->n + 1, frames, bad);
  CHECK(over == 0, "%s: %ld pictures over the caps", name, over); }
int main(int argc, char **argv) {
  const char *lib = argc > 1 ? argv[1] : "build/mac/libsbdts.dylib"; void *h = dlopen(lib, RTLD_NOW | RTLD_LOCAL); if (!h) { printf("no library: %s\n", dlerror()); return 2; }
  const sbd_sub_api *(*get)(void) = (const sbd_sub_api *(*)(void))dlsym(h, "sbd_sub_get"); A = get ? get() : NULL; if (!A || A->api() != SBD_SUB_VERSION) { printf("no subtitle decoders in %s\n", lib); return 2; }
  CHECK(A->open("S_TEXT/UTF8", NULL, 0) == NULL, "a text codec refused");
  /* PGS: two objects, then a clear, then a normal set built on the epoch's objects */
  { void *d = A->open("S_HDMV/PGS", NULL, 0); CHECK(d != NULL, "PGS opens");
    PgsObj o[2] = { { 0, 760, 900, 400, 60, 2 }, { 1, 100, 100, 300, 50, 1 } }; Buf b = { 0 }; sbd_sub_frame f;
    pgs_set(&b, 1920, 1080, 0x80, o, 2, 1); int r = dec1(d, &b, &f);
    CHECK(r == 1 && f.n == 2, "PGS epoch: 2 pictures (r %d n %d)", r, f.n);
    if (r == 1 && f.n == 2) { CHECK(f.cw == 1920 && f.ch == 1080, "PGS canvas 1920x1080 (%dx%d)", f.cw, f.ch); CHECK(f.end < 0, "PGS: until the next set (%.3f)", f.end);
      int wi = f.r[0].w == 400 ? 0 : 1, ri = 1 - wi;
      CHECK(f.r[wi].x == 760 && f.r[wi].y == 900 && f.r[wi].w == 400 && f.r[wi].h == 60, "PGS white block's place (%d,%d %dx%d)", f.r[wi].x, f.r[wi].y, f.r[wi].w, f.r[wi].h);
      CHECK(near(px(&f.r[wi], 10, 10), 255, 255, 255, 255) && near(px(&f.r[wi], 399, 59), 255, 255, 255, 255), "PGS white pixels (%d %d %d %d)", px(&f.r[wi], 10, 10)[0], px(&f.r[wi], 10, 10)[1], px(&f.r[wi], 10, 10)[2], px(&f.r[wi], 10, 10)[3]);
      CHECK(f.r[ri].x == 100 && f.r[ri].y == 100 && near(px(&f.r[ri], 150, 25), 255, 0, 0, 255), "PGS red block (%d,%d) %d %d %d", f.r[ri].x, f.r[ri].y, px(&f.r[ri], 150, 25)[0], px(&f.r[ri], 150, 25)[1], px(&f.r[ri], 150, 25)[2]); }
    A->free_frame(&f); b.n = 0;
    pgs_set(&b, 1920, 1080, 0x00, NULL, 0, 0); r = dec1(d, &b, &f); CHECK(r == 1 && f.n == 0, "PGS clear: nothing on screen (r %d n %d)", r, f.n); A->free_frame(&f); b.n = 0;
    pgs_set(&b, 1920, 1080, 0x00, o, 1, 0); r = dec1(d, &b, &f); CHECK(r == 1 && f.n == 1 && f.r[0].w == 400, "PGS normal set: the epoch's object again (r %d n %d)", r, f.n); A->free_frame(&f);
    A->flush(d); r = dec1(d, &b, &f); CHECK(r <= 0 || f.n == 0, "PGS normal set alone after a flush: nothing (its objects are in the epoch start)"); if (r > 0) A->free_frame(&f); b.n = 0;
    PgsObj big = { 0, 0, 0, 3600, 1000, 2 }; pgs_set(&b, 3840, 2160, 0x80, &big, 1, 1); A->flush(d); r = dec1(d, &b, &f); CHECK(r < 0, "PGS: a picture of 14 MB refused (r %d)", r); if (r > 0) A->free_frame(&f); b.n = 0;
    pgs_set(&b, 1920, 1080, 0x80, o, 2, 1); A->close(d); fuzz("PGS", "S_HDMV/PGS", NULL, 0, &b); buf_free(&b); }
  /* VobSub: a 200 x 40 block, red then white, shown 2 s */
  { const char *idx = vob_idx(); void *d = A->open("S_VOBSUB", (const unsigned char *)idx, (int)strlen(idx)); CHECK(d != NULL, "VobSub opens");
    Buf b = { 0 }; sbd_sub_frame f; vob_packet(&b, 260, 500, 200, 40, 2000); int r = dec1(d, &b, &f);
    CHECK(r == 1 && f.n == 1, "VobSub: one picture (r %d n %d)", r, f.n);
    if (r == 1 && f.n == 1) { const sbd_sub_rect *q = &f.r[0]; CHECK(f.cw == 720 && f.ch == 576, "VobSub canvas 720x576 (%dx%d)", f.cw, f.ch);
      CHECK(q->x == 260 && q->y == 500 && q->w == 200 && q->h == 40, "VobSub place (%d,%d %dx%d)", q->x, q->y, q->w, q->h);
      CHECK(near(px(q, 20, 5), 255, 0, 0, 255) && near(px(q, 20, 6), 255, 0, 0, 255), "VobSub left half red, both fields (%d %d %d %d)", px(q, 20, 5)[0], px(q, 20, 5)[1], px(q, 20, 5)[2], px(q, 20, 5)[3]);
      CHECK(near(px(q, 180, 30), 255, 255, 255, 255), "VobSub right half white (%d %d %d %d)", px(q, 180, 30)[0], px(q, 180, 30)[1], px(q, 180, 30)[2], px(q, 180, 30)[3]);
      CHECK(f.start < 0.001 && f.end > 1.9 && f.end < 2.1, "VobSub shown 0..2 s (%.3f..%.3f)", f.start, f.end); }
    A->free_frame(&f); A->close(d); fuzz("VobSub", "S_VOBSUB", (const unsigned char *)idx, (int)strlen(idx), &b); buf_free(&b); }
  /* DVB: a 100 x 20 red region, time-out 5 s, then a clear */
  { void *d = A->open("S_DVBSUB", DVB_EXTRA, 5); CHECK(d != NULL, "DVB opens");
    Buf b = { 0 }; sbd_sub_frame f; dvb_set(&b, 310, 500, 100, 20, 2, 5, 1, 0); int r = dec1(d, &b, &f);
    CHECK(r == 1 && f.n == 1, "DVB: one picture (r %d n %d)", r, f.n);
    if (r == 1 && f.n == 1) { const sbd_sub_rect *q = &f.r[0]; CHECK(f.cw == 720 && f.ch == 576, "DVB canvas 720x576 (%dx%d)", f.cw, f.ch);
      CHECK(q->x == 310 && q->y == 500 && q->w == 100 && q->h == 20, "DVB place (%d,%d %dx%d)", q->x, q->y, q->w, q->h);
      CHECK(near(px(q, 50, 10), 255, 0, 0, 255), "DVB red (%d %d %d %d)", px(q, 50, 10)[0], px(q, 50, 10)[1], px(q, 50, 10)[2], px(q, 50, 10)[3]);
      CHECK(f.end > 4.9 && f.end < 5.1, "DVB time-out 5 s (%.3f)", f.end); }
    A->free_frame(&f); b.n = 0; dvb_set(&b, 0, 0, 0, 0, 0, 5, 0, 1); r = dec1(d, &b, &f); CHECK(r == 1 && f.n == 0, "DVB clear: nothing (r %d n %d)", r, f.n); A->free_frame(&f); b.n = 0;
    dvb_set(&b, 310, 500, 100, 20, 2, 5, 1, 2); A->close(d); fuzz("DVB", "S_DVBSUB", DVB_EXTRA, 5, &b); buf_free(&b); }
  printf(fails ? "picsubs decoders: %d of %d checks FAILED\n" : "picsubs decoders: all ok (%d checks)\n", fails ? fails : checks, checks); return fails != 0; }
