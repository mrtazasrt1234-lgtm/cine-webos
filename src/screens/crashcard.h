/* The crash-report card: asks once, after a crash, whether reports may be sent by themselves (see crashcard.c) */
#ifndef SB_CRASHCARD_H
#define SB_CRASHCARD_H
void crashcard_tick(void);     /* every frame: shows it when a crash waits for an answer and Home is still */
int  crashcard_open(void);
int  crashcard_covers(void);   /* fully in: the page under it is hidden (not drawn) */
int  crashcard_fit_check(const char *assetDir); /* development: every language measured against the card; returns how many don't fit */
#endif
