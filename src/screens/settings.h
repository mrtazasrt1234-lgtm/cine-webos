#ifndef SB_SETTINGS_H
#define SB_SETTINGS_H
#include "core/app.h"
extern Screen setScreen;
void settings_open_about(void);
void settings_open_keys(void);    /* Settings > Keys (the TMDB key, the Trakt id) */
int  settings_apply_pref(const char *key, const char *value); /* a setting from outside (a phone): kept and applied as a change here is; 1 = it changed */
void settings_open_usb(void);     /* the USB notices: Playback, the USB drive's row */   /* the update notice: About, its first row */
/* Appearance's choices for one of its keys (accent, ssDelay, clockFormat, spoilers, bgTrailer, trailerPlace, bgTrailerVol):
   values and English labels, as Settings shows them (the Appearance studio on Home reads them here); their count */
int  settings_choices(const char *key, const char **values, const char **labels, int max);
const char *settings_look_default(const char *key);
/* the player's choices for one of its keys (seekStep, aspectMode, skipIntro, nextCard, subtitleSize, subsColor,
   subsOutlineColor, subsBgStyle, subsBright, subsAssStyle, seekPreviews, showChapters) and its default (the Player studio) */
int  settings_player_choices(const char *key, const char **values, const char **labels, int max, const char **def);
void settings_open_look_list(void); /* Settings › Appearance as the plain list (a Home with nothing to show) */
#endif
