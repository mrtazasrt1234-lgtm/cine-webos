/* Picture subtitles drawn by the app (PGS, VobSub, DVB) where the TV can't draw them: Samsung always, LG while a film
   plays converted, the Mac preview and the phones. The chosen track's packets (core/mkvsubs.c keeps them, only that
   track, only near the playhead) are decoded on a thread of their own by libsbdts (sbd_sub_get); the main thread only
   takes the finished picture and draws it. One picture at a time, shown from its start to its end or the next one. */
#ifndef SB_PICSUBS_H
#define SB_PICSUBS_H
#include "core/mkvsubs.h"
#define PIC_MAXR 16
typedef struct { int x, y, w, h; unsigned char *rgba; } PicRect;
typedef struct { unsigned id, gen; int n, cw, ch; double s, e; PicRect r[PIC_MAXR]; } PicFrame; /* e: when it goes (1e18 until the next is known); gen: the seek generation it was made for */
int  picsubs_available(void);            /* the library has the decoders (looked for in the background on the first ask: "no" until then) */
int  picsubs_known(void);                /* the library looked for (found or not): asks it on the first call */
int  picsubs_codec_ok(const char *codec); /* "S_HDMV/PGS", "S_VOBSUB", "S_DVBSUB" */
/* the source of packets: by default the film's reader (mkv_pic_at); the self-test passes its own */
typedef int (*PicSrc)(void *ud, double t, MkvPic *out, int max, double *next, unsigned *ser);
void picsubs_open(MkvSession *m, int n, const char *codec, const unsigned char *priv, long privLen); /* starts (or restarts) for that track */
void picsubs_open_src(PicSrc src, void *ud, const char *codec, const unsigned char *priv, long privLen);
void picsubs_close(void);                /* the thread finishes on its own; everything freed */
int  picsubs_on(void);
void picsubs_tick(double t);             /* main thread, each frame: the subtitle time (the viewer's delay applied); a jump is a seek */
void picsubs_reset(void);                /* the same file loaded again, a track change: nothing shown from before */
const PicFrame *picsubs_frame(double t); /* main thread: the picture to show at t (NULL none); valid until the next call */
int  picsubs_failed(void);               /* 1 once: three packets in a row could not be decoded (the caller chooses another) */
#endif
