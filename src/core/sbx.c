/* The account entries' codec: see sbx.h. The build secret is never whole in the binary (tools/build.sh: a table
   and per generation two index rows and a correction row, in the private build/<target>/sbxk.h); it is put
   together only inside derive(), used once for this account's keys and wiped. */
#include "core/sbx.h"
#include "core/sbrand.h"
#include "sbcrypto.h"
#include "sbxk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define NSTEP 7
static const size_t STEPS[NSTEP] = { 256, 512, 1024, 2048, 4096, 8192, 16384 };
size_t sbx_step(size_t n) { for (int i = 0; i < NSTEP; i++) if (n <= STEPS[i]) return STEPS[i]; return (n + 16383) / 16384 * 16384; }

static void wipe(void *p, size_t n) { volatile unsigned char *v = p; while (n--) *v++ = 0; }

/* ---- HKDF-SHA256 (RFC 5869) ---- */
void sbx_hkdf(const uint8_t *salt, size_t slen, const uint8_t *ikm, size_t ilen, const uint8_t *info, size_t nlen, uint8_t *out, size_t olen) {
  uint8_t prk[32], t[32], buf[32 + 256 + 1]; static const uint8_t zero[32];
  if (!salt || !slen) { salt = zero; slen = 32; }
  sbc_hmac_sha256(salt, slen, ikm, ilen, prk);
  size_t done = 0, tl = 0; uint8_t c = 1; if (nlen > 256) nlen = 256;
  while (done < olen) {
    memcpy(buf, t, tl); memcpy(buf + tl, info, nlen); buf[tl + nlen] = c++;
    sbc_hmac_sha256(prk, 32, buf, tl + nlen + 1, t); tl = 32;
    size_t k = olen - done < 32 ? olen - done : 32; memcpy(out + done, t, k); done += k; }
  wipe(prk, sizeof prk); wipe(t, sizeof t); wipe(buf, sizeof buf); }

/* ---- the keys ---- */
#define MAXG 8
#if SBX_GEN > 0
static const int NGEN = SBX_GEN > MAXG ? MAXG : SBX_GEN;
#else
static const int NGEN = 0;
#endif
static uint8_t testSecret[32]; static int testOn;
void sbx_test_secret(const uint8_t s[32]) { memcpy(testSecret, s, 32); testOn = 1; }
int sbx_on(void) { return testOn || NGEN > 0; }
static int gens(void) { return testOn ? 1 : NGEN; }

typedef struct { uint8_t s[32], i[32]; } Keys;
static Keys K[MAXG]; static char curAcct[80]; static int haveKeys;
/* labels: plain bytes, never words */
static const uint8_t LS[] = { 0x9e, 0x31, 0x07, 0xc2, 0x5d }, LI[] = { 0x9e, 0x31, 0x07, 0x4b, 0xa8 };

static void derive(int g, const char *a, Keys *k) {
  uint8_t sec[32], prk[32];
  if (testOn) memcpy(sec, testSecret, 32);
#if SBX_GEN > 0
  else { const unsigned char (*r)[32] = SBX_R[g]; for (int i = 0; i < 32; i++) { unsigned x = SBX_T[r[0][i]]; x ^= r[2][i]; x ^= SBX_T[r[1][i]]; sec[i] = (uint8_t)x; } }
#endif
  /* the secret is folded with the account and the generation, then let go: only the account's keys remain */
  uint8_t ikm[33]; memcpy(ikm, sec, 32); ikm[32] = (uint8_t)(g + 1); wipe(sec, sizeof sec);
  sbx_hkdf((const uint8_t *)a, strlen(a), ikm, sizeof ikm, LS, 3, prk, 32); wipe(ikm, sizeof ikm);
  sbx_hkdf(prk, 32, (const uint8_t *)a, strlen(a), LS, sizeof LS, k->s, 32);
  sbx_hkdf(prk, 32, (const uint8_t *)a, strlen(a), LI, sizeof LI, k->i, 32);
  wipe(prk, sizeof prk); }

/* ids already looked at: 0 unknown, 1 ours, 2 not ours */
#define NSEEN 512
static struct { char id[25]; uint8_t v; } seen[NSEEN]; static int seenAt;
int sbx_account(const char *a) {
  if (!sbx_on() || !a || !*a || strlen(a) >= sizeof curAcct) { haveKeys = 0; return 0; }
  if (haveKeys && !strcmp(a, curAcct)) return 1;
  wipe(K, sizeof K); memset(seen, 0, sizeof seen);
  for (int g = 0; g < gens(); g++) derive(g, a, &K[g]);
  snprintf(curAcct, sizeof curAcct, "%s", a); haveKeys = 1; return 1; }

static const char B32[] = "abcdefghijklmnopqrstuvwxyz234567";
static void b32(const uint8_t in[15], char out[25]) { /* 15 bytes = 120 bits = 24 characters */
  for (int i = 0; i < 24; i++) { int bit = i * 5, by = bit / 8, sh = bit % 8; unsigned v = (unsigned)in[by] << 8 | (by + 1 < 15 ? in[by + 1] : 0); out[i] = B32[(v >> (11 - sh)) & 31]; }
  out[24] = 0; }
static int unb32(const char *s, uint8_t out[15]) {
  if (strlen(s) != 24) return 0; memset(out, 0, 15);
  for (int i = 0; i < 24; i++) { const char *p = strchr(B32, s[i]); if (!p || !s[i]) return 0; unsigned v = (unsigned)(p - B32); int bit = i * 5;
    for (int b = 0; b < 5; b++) if (v & (16 >> b)) { int at = bit + b; out[at / 8] |= (uint8_t)(0x80 >> (at % 8)); } }
  return 1; }
static void id_of(const Keys *k, const char *name, char out[25]) {
  uint8_t h[32], raw[15], m[2 + 10]; size_t nl = strlen(name); uint8_t *msg = malloc(nl + 2); if (!msg) { out[0] = 0; return; }
  msg[0] = 'n'; msg[1] = '|'; memcpy(msg + 2, name, nl); sbc_hmac_sha256(k->i, 32, msg, nl + 2, h); free(msg);
  memcpy(raw, h, 10); m[0] = 't'; m[1] = '|'; memcpy(m + 2, raw, 10); sbc_hmac_sha256(k->i, 32, m, sizeof m, h); memcpy(raw + 10, h, 5);
  b32(raw, out); }
void sbx_id(const char *name, char out[25]) { if (!haveKeys) { out[0] = 0; return; } id_of(&K[gens() - 1], name, out); }
int sbx_is_ours(const char *id) {
  if (!haveKeys || !id || strlen(id) != 24) return 0;
  for (int i = 0; i < NSEEN; i++) if (seen[i].v && !strcmp(seen[i].id, id)) return seen[i].v == 1;
  uint8_t raw[15], h[32], m[12]; int ours = 0;
  if (unb32(id, raw)) for (int g = 0; g < gens() && !ours; g++) { m[0] = 't'; m[1] = '|'; memcpy(m + 2, raw, 10); sbc_hmac_sha256(K[g].i, 32, m, sizeof m, h); ours = !memcmp(h, raw + 10, 5); }
  snprintf(seen[seenAt].id, sizeof seen[seenAt].id, "%s", id); seen[seenAt].v = ours ? 1 : 2; seenAt = (seenAt + 1) % NSEEN;
  return ours; }

/* ---- base64url, no padding ---- */
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static char *b64u(const uint8_t *d, size_t n) {
  char *o = malloc(n / 3 * 4 + 5); if (!o) return NULL; size_t j = 0, i = 0;
  for (; i + 2 < n; i += 3) { unsigned v = (unsigned)d[i] << 16 | (unsigned)d[i + 1] << 8 | d[i + 2]; o[j++] = B64[v >> 18]; o[j++] = B64[(v >> 12) & 63]; o[j++] = B64[(v >> 6) & 63]; o[j++] = B64[v & 63]; }
  if (n - i == 1) { unsigned v = (unsigned)d[i] << 16; o[j++] = B64[v >> 18]; o[j++] = B64[(v >> 12) & 63]; }
  else if (n - i == 2) { unsigned v = (unsigned)d[i] << 16 | (unsigned)d[i + 1] << 8; o[j++] = B64[v >> 18]; o[j++] = B64[(v >> 12) & 63]; o[j++] = B64[(v >> 6) & 63]; }
  o[j] = 0; return o; }
static uint8_t *unb64u(const char *s, size_t *n) {
  size_t l = strlen(s); uint8_t *o = malloc(l * 3 / 4 + 3); if (!o) return NULL; size_t j = 0; unsigned acc = 0; int bits = 0;
  for (size_t i = 0; i < l; i++) { const char *p = strchr(B64, s[i]); if (!p || !s[i]) { free(o); return NULL; } acc = acc << 6 | (unsigned)(p - B64); bits += 6; if (bits >= 8) { bits -= 8; o[j++] = (uint8_t)(acc >> bits); } }
  *n = j; return o; }

/* ---- sealing ---- */
#define HEAD (2 + 12)
char *sbx_seal(const char *id, const char *name, const cJSON *value) {
  if (!haveKeys || !id || !name) return NULL;
  cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "k", name); cJSON_AddItemToObject(o, "v", value ? cJSON_Duplicate(value, 1) : cJSON_CreateNull());
  char *txt = cJSON_PrintUnformatted(o); cJSON_Delete(o); if (!txt) return NULL;
  uLong tl = (uLong)strlen(txt), zcap = compressBound(tl); uint8_t *z = malloc(zcap); if (!z || compress2(z, &zcap, (const Bytef *)txt, tl, 9) != Z_OK) { free(z); free(txt); return NULL; } free(txt);
  size_t step = sbx_step(4 + (size_t)zcap); uint8_t *box = calloc(1, HEAD + step + 16); if (!box) { free(z); return NULL; }
  uint8_t *pt = box + HEAD; pt[0] = (uint8_t)(zcap >> 24); pt[1] = (uint8_t)(zcap >> 16); pt[2] = (uint8_t)(zcap >> 8); pt[3] = (uint8_t)zcap; memcpy(pt + 4, z, zcap); free(z);
  int g = gens() - 1; box[0] = 1; box[1] = (uint8_t)(g + 1);
  if (!sb_random(box + 2, 12)) { free(box); return NULL; } /* (no good random source: nothing sealed) */
  sbc_gcm_encrypt(K[g].s, 256, box + 2, (const uint8_t *)id, strlen(id), pt, step, pt, box + HEAD + step);
  char *out = b64u(box, HEAD + step + 16); wipe(box, HEAD + step + 16); free(box); return out; }

cJSON *sbx_open(const char *id, const char *text, char *name, size_t cap) {
  if (name && cap) name[0] = 0;
  if (!haveKeys || !id || !text || !*text) return NULL;
  size_t n; uint8_t *box = unb64u(text, &n); if (!box) return NULL;
  cJSON *res = NULL; uint8_t *pt = NULL; char *txt = NULL;
  if (n < HEAD + 256 + 16 || box[0] != 1 || box[1] < 1 || box[1] > gens()) goto out;
  size_t step = n - HEAD - 16; if (sbx_step(step) != step) goto out;
  pt = malloc(step); if (!pt) goto out;
  if (!sbc_gcm_decrypt(K[box[1] - 1].s, 256, box + 2, (const uint8_t *)id, strlen(id), box + HEAD, step, box + HEAD + step, pt)) goto out; /* (another account, generation or id, or a changed byte) */
  { size_t zl = (size_t)pt[0] << 24 | (size_t)pt[1] << 16 | (size_t)pt[2] << 8 | pt[3]; if (zl > step - 4) goto out;
    uLong cap2 = (uLong)zl * 8 + 1024; for (int tries = 0; tries < 6; tries++, cap2 *= 4) { free(txt); txt = malloc(cap2 + 1); if (!txt) goto out; uLong got = cap2; int r = uncompress((Bytef *)txt, &got, pt + 4, (uLong)zl); if (r == Z_OK) { txt[got] = 0; break; } if (r != Z_BUF_ERROR) { free(txt); txt = NULL; goto out; } free(txt); txt = NULL; }
    if (!txt) goto out; }
  { cJSON *o = cJSON_Parse(txt); const cJSON *k = cJSON_GetObjectItemCaseSensitive(o, "k");
    if (cJSON_IsString(k)) { char want[25]; id_of(&K[box[1] - 1], k->valuestring, want); /* (the name inside must give this id: an entry copied to another id is refused) */
      if (!strcmp(want, id)) { if (name && cap) snprintf(name, cap, "%s", k->valuestring); res = cJSON_DetachItemFromObjectCaseSensitive(o, "v"); } }
    cJSON_Delete(o); }
out:
  if (pt) { wipe(pt, n > HEAD + 16 ? n - HEAD - 16 : 0); free(pt); } free(box); if (txt) { wipe(txt, strlen(txt)); free(txt); } return res; }
