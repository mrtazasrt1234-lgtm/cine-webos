/* tests/sbx: HKDF (RFC 5869), AES-256-GCM (the GCM specification's 256-bit cases), and the codec: round trips at
   every size step, refusals, ids, sizes on the wire, a build without the secret, and the time each step takes. */
#include "core/sbx.h"
#include "core/sbrand.h"
#include "sbcrypto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static size_t hex(const char *h, uint8_t *o) { size_t n = strlen(h) / 2; for (size_t i = 0; i < n; i++) { unsigned v; sscanf(h + 2 * i, "%2x", &v); o[i] = (uint8_t)v; } return n; }
static int same(const uint8_t *a, const char *h) { uint8_t b[256]; size_t n = hex(h, b); return !memcmp(a, b, n); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static void t_hkdf(void) {
  uint8_t ikm[22], salt[13], info[10], okm[42]; memset(ikm, 0x0b, 22); for (int i = 0; i < 13; i++) salt[i] = (uint8_t)i; for (int i = 0; i < 10; i++) info[i] = (uint8_t)(0xf0 + i);
  sbx_hkdf(salt, 13, ikm, 22, info, 10, okm, 42);
  CHECK(same(okm, "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865"), "HKDF RFC 5869 case 1");
  uint8_t ikm2[80], salt2[80], info2[80], okm2[82]; for (int i = 0; i < 80; i++) { ikm2[i] = (uint8_t)i; salt2[i] = (uint8_t)(0x60 + i); info2[i] = (uint8_t)(0xb0 + i); }
  sbx_hkdf(salt2, 80, ikm2, 80, info2, 80, okm2, 82);
  CHECK(same(okm2, "b11e398dc80327a1c8e7f78c596a49344f012eda2d4efad8a050cc4c19afa97c59045a99cac7827271cb41c65e590e09da3275600c2f09b8367793a9aca3db71cc30c58179ec3e87c14c01d5c1f3434f1d87"), "HKDF RFC 5869 case 2");
  sbx_hkdf(NULL, 0, ikm, 22, NULL, 0, okm, 42);
  CHECK(same(okm, "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4b61a96c8"), "HKDF RFC 5869 case 3");
}
static void t_gcm(void) {
  uint8_t k[32] = { 0 }, iv[12] = { 0 }, ct[64], tag[16], pt[64], p[64], aad[20];
  sbc_gcm_encrypt(k, 256, iv, NULL, 0, NULL, 0, ct, tag); CHECK(same(tag, "530f8afbc74536b9a963b4f1c4cb738b"), "GCM case 13");
  memset(p, 0, 16); sbc_gcm_encrypt(k, 256, iv, NULL, 0, p, 16, ct, tag);
  CHECK(same(ct, "cea7403d4d606b6e074ec5d3baf39d18") && same(tag, "d0d1c8a799996bf0265b98b5d48ab919"), "GCM case 14");
  hex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308", k); hex("cafebabefacedbaddecaf888", iv);
  hex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255", p);
  sbc_gcm_encrypt(k, 256, iv, NULL, 0, p, 64, ct, tag);
  CHECK(same(ct, "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad") && same(tag, "b094dac5d93471bdec1a502270e3cc6c"), "GCM case 15");
  hex("feedfacedeadbeeffeedfacedeadbeefabaddad2", aad); sbc_gcm_encrypt(k, 256, iv, aad, 20, p, 60, ct, tag);
  CHECK(same(ct, "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662") && same(tag, "76fc6ece0f4e1768cddf8853bb2d551b"), "GCM case 16");
  CHECK(sbc_gcm_decrypt(k, 256, iv, aad, 20, ct, 60, tag, pt) && !memcmp(pt, p, 60), "GCM case 16 opens");
  ct[3] ^= 1; CHECK(!sbc_gcm_decrypt(k, 256, iv, aad, 20, ct, 60, tag, pt), "GCM case 16 changed byte refused");
}
static cJSON *noise_value(size_t n) { /* incompressible text of about n bytes */
  char *s = malloc(n + 1); uint8_t r[4096]; size_t j = 0; static const char A[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  while (j < n) { sb_random(r, sizeof r); for (size_t i = 0; i < sizeof r && j < n; i++) s[j++] = A[r[i] % 62]; } s[n] = 0;
  cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "x", s); free(s); return o; }
static size_t wire_step(const char *text) { size_t l = strlen(text), bytes = l * 3 / 4; return bytes - 2 - 12 - 16; }

int main(void) {
  t_hkdf(); t_gcm();
  { uint8_t a[32], b[32]; CHECK(sb_random(a, 32) && sb_random(b, 32) && memcmp(a, b, 32), "random source answers"); }
  /* a build without the secret: nothing */
  CHECK(!sbx_on(), "no secret: off"); CHECK(!sbx_account("acct1"), "no secret: no keys");
  { char id[25]; sbx_id("profiles", id); CHECK(!id[0], "no secret: no id"); CHECK(!sbx_seal("x", "profiles", NULL), "no secret: nothing sealed"); }
  uint8_t sec[32]; for (int i = 0; i < 32; i++) sec[i] = (uint8_t)(i * 7 + 3); sbx_test_secret(sec);
  CHECK(sbx_on() && sbx_account("5f0c2e0a1b"), "keys for an account");
  char id[25], id2[25]; sbx_id("profiles", id); sbx_id("profiles", id2);
  CHECK(strlen(id) == 24 && !strcmp(id, id2), "same name, same id (%s)", id);
  { int ok = 1; for (const char *c = id; *c; c++) if (!strchr("abcdefghijklmnopqrstuvwxyz234567", *c)) ok = 0; CHECK(ok, "id is lowercase base32"); }
  sbx_id("prefs:abcdefgh", id2); CHECK(strcmp(id, id2), "another name, another id");
  CHECK(sbx_is_ours(id) && sbx_is_ours(id2), "our ids known as ours");
  CHECK(!sbx_is_ours("tt0111161") && !sbx_is_ours("origin:profiles"), "a title is not ours");
  { int hits = 0; uint8_t r[24]; char s[25]; for (int i = 0; i < 100000; i++) { sb_random(r, 24); for (int j = 0; j < 24; j++) s[j] = "abcdefghijklmnopqrstuvwxyz234567"[r[j] & 31]; s[24] = 0; hits += sbx_is_ours(s); }
    CHECK(hits == 0, "100,000 random ids never ours (%d)", hits); }
  /* round trips at every step, sizes on the wire only the steps */
  size_t sizes[] = { 10, 200, 400, 900, 1900, 3900, 8000, 16000, 20000, 40000 };
  printf("step       seal ms   open ms\n");
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    char nm[40]; snprintf(nm, sizeof nm, "lib:abcdefgh:tt%07zu", i); char eid[25]; sbx_id(nm, eid); cJSON *v = noise_value(sizes[i]);
    double t0 = now(); char *s = sbx_seal(eid, nm, v); double t1 = now(); char got[64]; cJSON *back = s ? sbx_open(eid, s, got, sizeof got) : NULL; double t2 = now();
    size_t st = s ? wire_step(s) : 0;
    CHECK(s && sbx_step(st) == st, "size on the wire is a step (%zu for %zu)", st, sizes[i]);
    CHECK(back && cJSON_Compare(back, v, 1) && !strcmp(got, nm), "round trip %zu", sizes[i]);
    printf("%6zu  %9.3f %9.3f\n", st, (t1 - t0) * 1000, (t2 - t1) * 1000);
    if (s && i == 3) {
      char *c = strdup(s); c[40] = c[40] == 'A' ? 'B' : 'A'; CHECK(!sbx_open(eid, c, NULL, 0), "a changed byte refused"); free(c);
      char other[25]; sbx_id("lib:abcdefgh:tt9999999", other); CHECK(!sbx_open(other, s, NULL, 0), "moved to another id refused");
      sbx_account("another-account"); CHECK(!sbx_open(eid, s, NULL, 0), "another account's key refused"); sbx_account("5f0c2e0a1b");
      CHECK(!sbx_open(eid, "", NULL, 0) && !sbx_open(eid, "{\"a\":1}", NULL, 0), "empty or plain refused"); }
    free(s); cJSON_Delete(back); cJSON_Delete(v); }
  { char small[25]; sbx_id("profiles", small); cJSON *v = cJSON_Parse("{\"v\":1,\"list\":[]}"); char *s = sbx_seal(small, "profiles", v); CHECK(s && wire_step(s) == 256, "a small entry is the 256 step"); free(s); cJSON_Delete(v); }
  printf("%d checks, %d failed\n", checks, fails);
  return fails ? 1 : 0; }
