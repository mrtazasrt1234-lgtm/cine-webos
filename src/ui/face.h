/* The faces of the profiles: no picture files. A face is one of 16 characters (animals and a few creatures) on a disc
   of one of 20 colours: the seed names the character (seed % FACE_KINDS), the palette the disc, 5 bytes to sync and
   the same on every platform. Drawn live with circles and rounded boxes each frame (nothing rasterised, no texture,
   nothing to wait for), so they are alive: they breathe, blink, look about, and a few twitch an ear or an antenna. */
#ifndef SB_FACE_H
#define SB_FACE_H
#include <stdint.h>

#define FACE_PALETTES 20
#define FACE_KINDS 16
#define FACE_STARTERS FACE_KINDS
extern const unsigned face_starters[FACE_STARTERS];  /* the characters, in the order the grid shows them */

typedef struct { float lookX, lookY; /* -1..1: where the eyes look */ float blink; /* 0 open .. 1 shut */ float squint; /* 0..1 */ float turn; /* -1..1: the head turned inside its disc (a shake: no) */ } FaceLife;

void     face_colors(int pal, uint32_t *ground, uint32_t *figure); /* a palette's colour (0xAARRGGBB); figure: the same */
uint32_t face_glow(unsigned seed, int pal);         /* the colour the page's glows and highlights take for this face */
int      face_kind(unsigned seed);                  /* which character (0..FACE_KINDS-1) */
void     face_tick(float dt);                       /* once a frame: the faces' own clock (breathing, blinking) */
/* a face centred on (cx, cy), d across (layout units); life NULL: it lives by itself (blinks, glances about) */
void     face_draw(unsigned seed, int pal, float cx, float cy, float d, const FaceLife *life, float alpha);
void     face_cache_clear(void);                    /* (nothing kept: kept for the callers) */
#endif
