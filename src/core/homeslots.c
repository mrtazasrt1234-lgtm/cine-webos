#include "core/homeslots.h"
#include "core/store.h"
#include "core/live.h"
#include "core/taste.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

/* an entry of the saved layout read in today's keys: an old position key (c:a2_0) taken as the catalog that has it now */
static const char *now_key(const char *k, const HomeSlot *out, int n, const CatalogDef *defs) {
  if (strncmp(k, "c:a", 3)) return k;
  for (int i = 0; i < n; i++) if (out[i].kind == 3 && defs[out[i].d].okey[0] && !strcmp(k + 2, defs[out[i].d].okey)) return out[i].key;
  return k; }
int home_slots(HomeSlot *out, int max, const CatalogDef *defs, int nd, int band) {
  static const char *const SK[4] = { "cw", "up", "fy", "live" }, *const ST[4] = { "Continue Watching", "Upcoming episodes", "For you", "Live TV" }; static const int KD[4] = { 0, 1, 4, 2 }; int n = 0;
  for (int i = 0; i < 4 && n < max; i++) { if (KD[i] == 2 && !band) continue; if (KD[i] == 4 && !SB_TASTE_ROW) continue; HomeSlot *h = &out[n++]; memset(h, 0, sizeof *h); snprintf(h->key, sizeof h->key, "%s", SK[i]); snprintf(h->title, sizeof h->title, "%s", ST[i]); h->kind = KD[i]; h->d = -1; }
  for (int d = 0; d < nd && n < max; d++) { if (band && live_type(defs[d].type)) continue; HomeSlot *h = &out[n++]; memset(h, 0, sizeof *h);
    snprintf(h->key, sizeof h->key, "c:%.76s", defs[d].key[0] ? defs[d].key : defs[d].url); snprintf(h->title, sizeof h->title, "%s", defs[d].title); h->kind = 3; h->d = d; }
  cJSON *lay = cJSON_Parse(store_get("homeLayout", "")); cJSON *o = cJSON_GetObjectItemCaseSensitive(lay, "o"), *hd = cJSON_GetObjectItemCaseSensitive(lay, "h"), *e; int moved = 0;
  /* old position keys: read in today's (once), and saved so */
  cJSON *lists[2] = { o, hd }; for (int l = 0; l < 2; l++) cJSON_ArrayForEach(e, lists[l]) if (cJSON_IsString(e) && !strncmp(e->valuestring, "c:a", 3)) { const char *nk = now_key(e->valuestring, out, n, defs); if (nk != e->valuestring) { cJSON_SetValuestring(e, nk); moved = 1; } }
  if (moved) { char *s = cJSON_PrintUnformatted(lay); if (s) { store_set("homeLayout", s); cJSON_free(s); } fprintf(stderr, "[home] layout keys moved to stable ones\n"); }
  float prev = -1;
  for (int i = 0; i < n; i++) { int pos = -1, k = 0; cJSON_ArrayForEach(e, o) { if (cJSON_IsString(e) && !strcmp(e->valuestring, out[i].key)) { pos = k; break; } k++; }
    out[i].rank = pos >= 0 ? (float)pos : prev + 0.01f; prev = out[i].rank;
    cJSON_ArrayForEach(e, hd) if (cJSON_IsString(e) && !strcmp(e->valuestring, out[i].key)) out[i].hidden = 1;
    if (out[i].kind == 4 && pos < 0) out[i].hidden = 1; } /* (For you: off until the person turns it on in Home Studio) */
  cJSON_Delete(lay);
  for (int a = 1; a < n; a++) for (int c = a; c > 0 && out[c].rank < out[c - 1].rank; c--) { HomeSlot t = out[c]; out[c] = out[c - 1]; out[c - 1] = t; } /* (stable: equal ranks keep the default order) */
  return n; }
