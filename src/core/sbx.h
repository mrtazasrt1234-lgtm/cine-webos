/* The account entries' codec (core/profcarry.c is its one user). Per account, two keys are derived with HKDF-SHA256
   from a build secret (salt: the account's _id): one seals, one names. An entry's id is 24 base32 characters,
   R = HMAC(idkey, "n|" + name)[0..10) then T = HMAC(idkey, "t|" + R)[0..5): the same name gives the same id on every
   device, and an id is known as ours by its T without fetching it. The payload {"k": name, "v": value} is deflated,
   given a 4-byte length, zero filled to a size step (256, 512 ... 16384, then multiples of 16384) and sealed with
   AES-256-GCM (12 random bytes of nonce, the id as associated data): [1][generation][nonce][sealed][tag], base64url.
   A build without the secret (SBX_GEN 0) has none of it: sbx_on() is 0 and nothing is read or written. */
#ifndef SB_SBX_H
#define SB_SBX_H
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

int    sbx_on(void);                               /* a secret is built in */
int    sbx_account(const char *acctId);           /* the keys for this account (again only when it changes); 0: none */
void   sbx_id(const char *name, char out[25]);     /* an entry's id for a name (newest generation) */
int    sbx_is_ours(const char *id);                /* one of this account's entries (any generation) */
char  *sbx_seal(const char *id, const char *name, const cJSON *value); /* base64url text (free it), NULL: not sealed */
cJSON *sbx_open(const char *id, const char *text, char *name, size_t cap); /* the value (delete it), NULL: not ours / not opened */
size_t sbx_step(size_t n);                         /* the size step n bytes are filled up to */

/* exposed for the tests */
void sbx_hkdf(const uint8_t *salt, size_t slen, const uint8_t *ikm, size_t ilen, const uint8_t *info, size_t nlen, uint8_t *out, size_t olen);
void sbx_test_secret(const uint8_t s[32]);         /* tests: use this secret as generation 1 (a build without one too) */
#endif
