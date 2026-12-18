/* Cine: Cinemana as the app's one built-in addon. Addresses "cine://cinemana/<resource>/<type>/<id>[/<extra>].json"
   (and ".../manifest.json") are answered here in the Stremio addon format, from Cinemana's API. core/net.c hands them
   over on its worker threads, so everything above (rows, Discover, title pages, streams, subtitles) is unchanged. */
#ifndef SB_CINE_H
#define SB_CINE_H
#include <stddef.h>

#define CINE_BASE "cine://cinemana"
#define CINE_MANIFEST CINE_BASE "/manifest.json"

int cine_is(const char *url);
/* any thread: the answer as a malloc'd NUL-terminated JSON text (NULL and *status 0 when Cinemana did not answer) */
unsigned char *cine_answer(const char *url, size_t *len, int *status);
/* the account (main thread): the tokens the worker threads use ("" both: signed out), and the ones it renewed since
   (1 once: kept by the caller) */
void cine_set_tokens(const char *access, const char *refresh);
void cine_keys_init(const char *dataDir); /* the SubSource key: built in and kept on the TV, or the kept one */
int  cine_take_renewed(char *access, size_t acap, char *refresh, size_t rcap);
#endif
