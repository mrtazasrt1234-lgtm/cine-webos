/* Home / Discover / Library: one engine (a hero above rows of cards) with three data sources. */
#ifndef SB_BOARD_H
#define SB_BOARD_H
#include "core/app.h"
extern Screen homeScreen, discScreen, libScreen;
int  board_home_ready(void);
void tabs_warm_tick(void);    /* after start: the other tabs' first screens made ready in the background */    /* the first rows' posters are in, the hero is set, the backdrop is up */
void board_invalidate(void);    /* the library changed: Home and Library rebuild when shown */
void board_rebuild(void);       /* the board on screen reloads its rows in place, focus kept */
int  board_spot_up(void);
int  board_shelf_card(void);  /* Discover's For you shelf: the trailer plays in its unfolded poster */
int  board_sample(Item *out, int max, char *rowTitle, int cap); /* titles from Home's first poster rows (Discover's when Home has none) and the first one's title, for the guide's pictures */       /* Discover's spotlight has the focus (it moves on by itself: no background trailer) */
void board_playing_mark(float x, float y, float h, float a); /* a poster's "its trailer plays" mark, at a (the melt) */
int board_row_items(const char *id, const Item **items); /* the focused row's cards, when it lists id */
/* Edit Home: every row Home can have, in the person's order (homeLayout), with its hidden flag; kind 0 Continue
   Watching, 1 Upcoming, 2 Live TV, 3 a catalog (d: its index among the home catalogs) */
#include "core/homeslots.h" /* HomeSlot */
int  board_home_slots(HomeSlot *out, int max);
int  board_trailer_rect(float *x, float *y, float *w, float *h); /* the focused poster grown into a 16:9 card (a trailer in the poster); (Unfold: its open card's art, nothing grows); 0 when the focus is on none that can grow */
void board_home_relayout(void); /* homeLayout changed: Home's rows made again in the new order, focus kept */
void board_home_rescale(void);  /* homeScale changed: Home's cards and rows at the new size */
/* Home's backdrop as its layout wants it (the backdrop asks once a frame; anywhere else: the full screen, as before):
   fade its opacity (Unfold: none); flat the colour under it, its alpha how much (0: the page's) */
typedef struct { float fade; uint32_t flat; } BgFace;
void board_bg_face(BgFace *f);
int  board_bg_hidden(void);     /* no background trailer behind Home now (Unfold) */
void board_glass_under(void);   /* Home's layout's own shading over the backdrop (Cinema's veils, Unfold's glow), for the glass's picture of the page */
unsigned board_glass_sig(void); /* changes whenever that shading does */
int  homeedit_glass(void);      /* the studio's rail and card are showing: the glass needs the whole page, not only the bar's strip */
/* the guide's picture of Home as it is (Classic) or of Discover (disc), drawn with Home's own pieces from the titles given:
   the hero (its title), Continue Watching (cw) and a row of posters; row: the focused row (0 Continue Watching, 1 the
   posters, between: gliding from one to the other; Discover: the grid's line, -1 the spotlight), col its focused card,
   off the focused row's scroll, hold 0..1 held on it, heroA the hero's opacity; owner keeps the cards' lift apart.
   Out: the focused card as drawn (fx, fy, fw, fh) */
typedef struct { const Item *hero, *cw, *posters; int ncw, nposters, col, disc; const char *cwTitle, *rowTitle; float row, off, hold, heroA; const void *owner; float fx, fy, fw, fh; } BoardPic;
void board_picture(BoardPic *p);
void board_more_like(const Item *it); /* Discover: the spotlight on that title's nearest titles (More like this) */
#endif
