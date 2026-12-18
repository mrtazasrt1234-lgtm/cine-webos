/* Test packets for the picture subtitle decoders, made here (no film needed): PGS display sets, VobSub SPU packets
   with their .idx palette, DVB subtitle segments. Each picture is solid blocks of colour, so what comes out can be
   checked pixel by pixel. */
#ifndef PICSUBS_FIXTURES_H
#define PICSUBS_FIXTURES_H
#include <stddef.h>
typedef struct { unsigned char *b; size_t n, cap; } Buf;
void buf_put(Buf *b, const void *p, size_t n);
void buf_u8(Buf *b, unsigned v);
void buf_u16(Buf *b, unsigned v);
void buf_free(Buf *b);
/* PGS: one object of w x h in colour index ci, at x,y on a cw x ch frame */
typedef struct { int id, x, y, w, h, ci; } PgsObj;
/* state 0x80 epoch start, 0x40 acquisition point, 0 normal; nobj 0: a clear. withObjects 0: the composition only (the objects from an earlier set) */
void pgs_set(Buf *b, int cw, int ch, int state, const PgsObj *o, int nobj, int withObjects);
/* VobSub: one SPU packet, a w x h block of colours (left half colour index 1, right half 2) at x,y, stop after stopMs */
void vob_packet(Buf *b, int x, int y, int w, int h, int stopMs);
const char *vob_idx(void); /* its .idx: size 720x576, a palette (1 = red, 2 = white) */
/* DVB: a page with one region of w x h (8-bit pixels, colour index 1) at x,y, page state (1 acquisition, 2 mode change),
   time-out in seconds; nreg 0: a clear */
void dvb_set(Buf *b, int x, int y, int w, int h, int state, int timeout, int nreg, int ver); /* ver: the segments' version (a page the same version as the last is ignored) */
extern const unsigned char DVB_EXTRA[5];
#endif
