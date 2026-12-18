#include "fixtures.h"
#include <stdlib.h>
#include <string.h>
void buf_put(Buf *b, const void *p, size_t n) { if (b->n + n > b->cap) { b->cap = (b->n + n) * 2 + 64; b->b = realloc(b->b, b->cap); } memcpy(b->b + b->n, p, n); b->n += n; }
void buf_u8(Buf *b, unsigned v) { unsigned char c = (unsigned char)v; buf_put(b, &c, 1); }
void buf_u16(Buf *b, unsigned v) { buf_u8(b, v >> 8); buf_u8(b, v & 255); }
static void buf_u24(Buf *b, unsigned v) { buf_u8(b, v >> 16); buf_u8(b, (v >> 8) & 255); buf_u8(b, v & 255); }
void buf_free(Buf *b) { free(b->b); memset(b, 0, sizeof *b); }
static void seg(Buf *b, int type, const Buf *d) { buf_u8(b, type); buf_u16(b, (unsigned)d->n); if (d->n) buf_put(b, d->b, d->n); }

/* ---- PGS ---- */
static void pgs_rle(Buf *b, int w, int h, int ci) { /* every line one run of ci */
  for (int y = 0; y < h; y++) { int left = w;
    while (left > 0) { int len = left > 16383 ? 16383 : left;
      if (len < 3) { for (int k = 0; k < len; k++) buf_u8(b, ci); }
      else if (len < 64) { buf_u8(b, 0); buf_u8(b, 0x80 | len); buf_u8(b, ci); }
      else { buf_u8(b, 0); buf_u8(b, 0xC0 | (len >> 8)); buf_u8(b, len & 255); buf_u8(b, ci); }
      left -= len; }
    buf_u8(b, 0); buf_u8(b, 0); } }
void pgs_set(Buf *b, int cw, int ch, int state, const PgsObj *o, int nobj, int withObjects) {
  Buf d = { 0 };
  buf_u16(&d, cw); buf_u16(&d, ch); buf_u8(&d, 0x10); buf_u16(&d, 1); buf_u8(&d, state); buf_u8(&d, 0); buf_u8(&d, 0); buf_u8(&d, nobj);
  for (int i = 0; i < nobj; i++) { buf_u16(&d, o[i].id); buf_u8(&d, i); buf_u8(&d, 0); buf_u16(&d, o[i].x); buf_u16(&d, o[i].y); }
  seg(b, 0x16, &d); d.n = 0;
  buf_u8(&d, nobj); for (int i = 0; i < nobj; i++) { buf_u8(&d, i); buf_u16(&d, o[i].x); buf_u16(&d, o[i].y); buf_u16(&d, o[i].w); buf_u16(&d, o[i].h); }
  seg(b, 0x17, &d); d.n = 0;
  if (withObjects && nobj) {
    buf_u8(&d, 0); buf_u8(&d, 0); /* palette 0, version 0: 1 red, 2 white, 3 blue (Y Cr Cb A, BT.709) */
    buf_u8(&d, 1); buf_u8(&d, 63); buf_u8(&d, 240); buf_u8(&d, 102); buf_u8(&d, 255);
    buf_u8(&d, 2); buf_u8(&d, 235); buf_u8(&d, 128); buf_u8(&d, 128); buf_u8(&d, 255);
    buf_u8(&d, 3); buf_u8(&d, 32); buf_u8(&d, 118); buf_u8(&d, 240); buf_u8(&d, 255);
    seg(b, 0x14, &d); d.n = 0;
    for (int i = 0; i < nobj; i++) { Buf r = { 0 }; pgs_rle(&r, o[i].w, o[i].h, o[i].ci);
      buf_u16(&d, o[i].id); buf_u8(&d, 0); buf_u8(&d, 0xC0); buf_u24(&d, (unsigned)r.n + 4); buf_u16(&d, o[i].w); buf_u16(&d, o[i].h); buf_put(&d, r.b, r.n); buf_free(&r);
      seg(b, 0x15, &d); d.n = 0; } }
  seg(b, 0x80, &d); buf_free(&d); }

/* ---- VobSub ---- */
typedef struct { Buf *b; int half; unsigned cur, have; } Nib;
static void nib(Nib *n, unsigned v) { if (!n->have) { n->cur = v << 4; n->have = 1; } else { buf_u8(n->b, n->cur | v); n->have = 0; } }
static void nib_align(Nib *n) { if (n->have) nib(n, 0); }
static void vob_run(Nib *n, int count, int c) {
  while (count > 0) { int k = count > 255 ? 255 : count; unsigned v = (unsigned)(k << 2 | c);
    if (k < 4) nib(n, v); else if (k < 16) { nib(n, v >> 4); nib(n, v & 15); } else if (k < 64) { nib(n, 0); nib(n, v >> 4); nib(n, v & 15); } else { nib(n, 0); nib(n, v >> 8); nib(n, (v >> 4) & 15); nib(n, v & 15); }
    count -= k; } }
static void vob_field(Buf *b, int w, int lines) { Nib n = { b, 0, 0, 0 };
  for (int y = 0; y < lines; y++) { vob_run(&n, w / 2, 1); vob_run(&n, w - w / 2, 2); nib_align(&n); } }
void vob_packet(Buf *b, int x, int y, int w, int h, int stopMs) {
  Buf px = { 0 }; vob_field(&px, w, (h + 1) / 2); size_t off2 = px.n; vob_field(&px, w, h / 2);
  size_t ctrl = 4 + px.n; Buf c = { 0 };
  /* sequence 1: at 0, colours 1 and 2 (palette entries 1, 2), opaque, the place, the fields, start */
  size_t s2 = ctrl + 4 + 1 + 3 + 3 + 7 + 5 + 1; /* (where sequence 2 begins) */
  buf_u16(&c, 0); buf_u16(&c, (unsigned)s2);
  buf_u8(&c, 0x01);
  buf_u8(&c, 0x03); buf_u8(&c, 0x02); buf_u8(&c, 0x10); /* colormap: pixel 1 -> palette entry 1 (red), pixel 2 -> entry 2 (white) */
  buf_u8(&c, 0x04); buf_u8(&c, 0x0F); buf_u8(&c, 0xF0); /* alpha: pixels 1 and 2 opaque, 0 clear */
  int x2 = x + w - 1, y2 = y + h - 1; buf_u8(&c, 0x05); buf_u8(&c, x >> 4); buf_u8(&c, ((x & 15) << 4) | (x2 >> 8)); buf_u8(&c, x2 & 255); buf_u8(&c, y >> 4); buf_u8(&c, ((y & 15) << 4) | (y2 >> 8)); buf_u8(&c, y2 & 255);
  buf_u8(&c, 0x06); buf_u16(&c, 4); buf_u16(&c, (unsigned)(4 + off2));
  buf_u8(&c, 0xFF);
  /* sequence 2: the stop */
  unsigned date = (unsigned)((stopMs * 90) >> 10); buf_u16(&c, date); buf_u16(&c, (unsigned)s2); buf_u8(&c, 0x02); buf_u8(&c, 0xFF);
  buf_u16(b, (unsigned)(ctrl + c.n)); buf_u16(b, (unsigned)ctrl); buf_put(b, px.b, px.n); buf_put(b, c.b, c.n); buf_free(&px); buf_free(&c); }
const char *vob_idx(void) { return "# VobSub index file, v7\nsize: 720x576\npalette: 000000, ff0000, ffffff, 0000ff, 000000, 000000, 000000, 000000, 000000, 000000, 000000, 000000, 000000, 000000, 000000, 000000\n"; }

/* ---- DVB ---- */
const unsigned char DVB_EXTRA[5] = { 0, 1, 0, 1, 0x10 };
static void dseg(Buf *b, int type, const Buf *d) { buf_u8(b, 0x0F); buf_u8(b, type); buf_u16(b, 1); buf_u16(b, (unsigned)d->n); if (d->n) buf_put(b, d->b, d->n); }
void dvb_set(Buf *b, int x, int y, int w, int h, int state, int timeout, int nreg, int ver) {
  Buf d = { 0 };
  buf_u8(b, 0x20); buf_u8(b, 0x00); /* the PES data identifier and stream id, as a muxer may keep them */
  buf_u8(&d, 0); buf_u16(&d, 719); buf_u16(&d, 575); dseg(b, 0x14, &d); d.n = 0; /* display definition: version 0, 720 x 576 */
  buf_u8(&d, timeout); buf_u8(&d, ((ver & 15) << 4) | (state << 2) | 3); for (int i = 0; i < nreg; i++) { buf_u8(&d, 1); buf_u8(&d, 0); buf_u16(&d, x); buf_u16(&d, y); } dseg(b, 0x10, &d); d.n = 0;
  if (nreg) {
    buf_u8(&d, 1); buf_u8(&d, (ver & 15) << 4); buf_u16(&d, w); buf_u16(&d, h); buf_u8(&d, (3 << 5) | (3 << 2)); buf_u8(&d, 1); buf_u8(&d, 0); buf_u8(&d, 0);
    buf_u16(&d, 1); buf_u16(&d, 0); buf_u16(&d, 0); dseg(b, 0x11, &d); d.n = 0; /* region 1: 8-bit, CLUT 1, object 1 at 0,0 */
    buf_u8(&d, 1); buf_u8(&d, (ver & 15) << 4); buf_u8(&d, 1); buf_u8(&d, 0x20 | 1); buf_u8(&d, 82); buf_u8(&d, 240); buf_u8(&d, 90); buf_u8(&d, 0); dseg(b, 0x12, &d); d.n = 0; /* CLUT 1: entry 1 red (8-bit, full range) */
    Buf px = { 0 }; for (int yy = 0; yy < (h + 1) / 2; yy++) { buf_u8(&px, 0x12); for (int xx = 0; xx < w; xx++) buf_u8(&px, 1); buf_u8(&px, 0); buf_u8(&px, 0xF0); } /* (a full line: FFmpeg's reader stops at the width and takes one end byte) */
    buf_u16(&d, 1); buf_u8(&d, (ver & 15) << 4); buf_u16(&d, (unsigned)px.n); buf_u16(&d, 0); buf_put(&d, px.b, px.n); buf_free(&px); dseg(b, 0x13, &d); d.n = 0; }
  dseg(b, 0x80, &d); buf_free(&d); }
