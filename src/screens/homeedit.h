/* The Appearance studio (made in screens/board.c, where Home's rows are): every Appearance setting changed on the real
   Home and seen there at once. A slim glass rail on the trailing edge (Colour, Layout, Rows, Trailers, Spoilers, Clock,
   Screensaver) and one small card beside it with the focused category's choices: focus previews, OK keeps, leaving puts
   the kept value back. Rows opens Arrange rows (OK picks a row up, Up / Down carries it, OK sets it down; its eye hides
   or shows it). Saved as the same keys Settings › Appearance uses (homeLayout / homeScale / homeStyle, accent, ...). */
#ifndef SB_HOMEEDIT_H
#define SB_HOMEEDIT_H
#include "core/stremio.h"
void homeedit_open(void);      /* on Home */
void homeedit_open_home(void); /* from elsewhere (Settings): Home first, then the editor over it */
int  homeedit_on(void);
int  home_rows_only(void);      /* (weak, 0 here) 1: Edit Home is only Arrange rows (opens there; Reset clears homeLayout alone; homeScale / homeStyle passed through); its Settings row reads "Arrange rows" */
int  home_edit_available(void); /* this face has Edit Home (weak, 1 here: a face that has none overrides it with 0; Home then shows at 100% in Classic, the stored homeScale / homeStyle passed through untouched) */
void homeedit_home_tick(void); /* Home calls it each frame */
const Item *homeedit_trailer_item(float *wait); /* the title whose trailer the studio previews now (wait: the rest before it), NULL none */
int  homeedit_keeps_trailer(int key); /* this key changes the studio's trailer volume: the trailer playing goes on */
/* Settings' big picture of it: the studio playing on its own over Home in (x, y, w, h), corners r (0: none drawn);
   free its pictures when that page is not shown */
int  homeedit_demo_draw(float x, float y, float w, float h, float r, float a);
void homeedit_demo_free(void);
#endif
