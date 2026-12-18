/* the three SDL calls core/picsubs.c makes, for the host test */
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
static inline char *SDL_GetBasePath(void) { const char *b = getenv("PICSUBS_LIB_DIR"); return strdup(b ? b : "build/mac/"); }
static inline void SDL_free(void *p) { free(p); }
static inline void SDL_Delay(unsigned ms) { usleep(ms * 1000); }
