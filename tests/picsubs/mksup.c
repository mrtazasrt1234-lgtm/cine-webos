/* Writes a .sup (PGS as a Blu-ray holds it: each segment behind "PG", its PTS and DTS) for a test film: a timeline of
   display sets made by fixtures.c, to be muxed into an MKV with ffmpeg (tests/picsubs/mkfilm.sh) */
#include "fixtures.h"
#include <stdio.h>
#include <stdlib.h>
static void put_set(FILE *f, const Buf *b, double t) { unsigned pts = (unsigned)(t * 90000);
  for (size_t i = 0; i + 3 <= b->n; ) { size_t sz = (size_t)(b->b[i + 1] << 8 | b->b[i + 2]); unsigned char h[10] = { 'P', 'G', pts >> 24, pts >> 16, pts >> 8, pts, 0, 0, 0, 0 }; fwrite(h, 1, 10, f); fwrite(b->b + i, 1, 3 + sz, f); i += 3 + sz; } }
int main(int argc, char **argv) {
  FILE *f = fopen(argc > 1 ? argv[1] : "subs.sup", "wb"); if (!f) return 1;
  PgsObj w = { 0, 760, 920, 400, 60, 2 }, r = { 0, 100, 100, 300, 50, 1 }, two[2] = { { 0, 760, 920, 400, 60, 2 }, { 1, 100, 100, 300, 50, 1 } };
  for (int c = 0; c < 6; c++) { double base = c * 10; Buf b = { 0 };
    pgs_set(&b, 1920, 1080, 0x80, &w, 1, 1); put_set(f, &b, base + 2); b.n = 0;          /* white at the bottom */
    pgs_set(&b, 1920, 1080, 0x00, NULL, 0, 0); put_set(f, &b, base + 4); b.n = 0;        /* cleared */
    pgs_set(&b, 1920, 1080, 0x80, two, 2, 1); put_set(f, &b, base + 5); b.n = 0;         /* both: two windows */
    pgs_set(&b, 1920, 1080, 0x00, &r, 1, 0); put_set(f, &b, base + 7); b.n = 0;          /* a normal set: the red alone, from the epoch at 5 */
    pgs_set(&b, 1920, 1080, 0x00, NULL, 0, 0); put_set(f, &b, base + 9); buf_free(&b); } /* cleared */
  fclose(f); return 0; }
