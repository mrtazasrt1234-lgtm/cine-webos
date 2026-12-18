/* Random bytes for the whole app, from the system's own source only (Apple's arc4random_buf, Linux's getrandom or
   /dev/urandom, Windows' BCryptGenRandom). It fails closed: 0 when no source answered in full, and the caller then
   does without (a sealed entry is not written, a lock code is not set) rather than use weak numbers. */
#ifndef SB_RAND_H
#define SB_RAND_H
#include <stddef.h>
int sb_random(void *buf, size_t n); /* 1: buf filled; 0: no source (buf zeroed) */
#endif
