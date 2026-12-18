/* tests/homeslots: Home's row order rule (src/core/homeslots.c): the default order, a saved order and hidden rows, a
   catalog not in the saved order after the row it follows, the live row, and old position keys moved to stable ones */
#include "core/homeslots.h"
#include "core/store.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <SDL2/SDL.h>
Uint32 SDL_GetTicks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (Uint32)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
void plat_thread_background(int n) { (void)n; }
int live_type(const char *t) { return t && (!strcmp(t, "tv") || !strcmp(t, "channel")); }
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { fails++; printf("FAIL %s\n", m); } } while (0)
static CatalogDef D[4];
static void def(int i, const char *key, const char *okey, const char *type, const char *title) { memset(&D[i], 0, sizeof D[i]); snprintf(D[i].key, sizeof D[i].key, "%s", key); snprintf(D[i].okey, sizeof D[i].okey, "%s", okey); snprintf(D[i].type, sizeof D[i].type, "%s", type); snprintf(D[i].title, sizeof D[i].title, "%s", title); }
static const char *order(HomeSlot *s, int n) { static char b[400]; b[0] = 0; for (int i = 0; i < n; i++) { strcat(b, s[i].key); if (s[i].hidden) strcat(b, "*"); if (i < n - 1) strcat(b, ","); } return b; }
int main(void) {
  const char *dir = "/tmp/sb_homeslots_test"; char cmd[200]; snprintf(cmd, sizeof cmd, "rm -rf %s && mkdir -p %s", dir, dir); if (system(cmd)) {} store_init(dir);
  def(0, "hAAA", "a0_0", "movie", "Popular"); def(1, "hBBB", "a0_1", "series", "Series"); def(2, "hCCC", "a1_0", "tv", "Channels"); def(3, "hDDD", "a2_0", "movie", "Other");
  HomeSlot s[10]; int n;
  n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "cw,up,fy*,live,c:hAAA,c:hBBB,c:hDDD"), "default: cw, up, For you (off), live, the catalogs (a live one held by the live row)");
  n = home_slots(s, 10, D, 4, 0); CHECK(!strcmp(order(s, n), "cw,up,fy*,c:hAAA,c:hBBB,c:hCCC,c:hDDD"), "no live row: a live catalog is a row of its own");
  store_set("homeLayout", "{\"o\":[\"c:hDDD\",\"cw\",\"live\",\"up\",\"c:hAAA\"],\"h\":[\"up\"]}");
  n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "c:hDDD,cw,live,up*,fy*,c:hAAA,c:hBBB"), "saved order and hidden; one not saved goes after the row it follows");
  store_set("homeLayout", "{\"o\":[\"c:a2_0\",\"cw\",\"up\",\"live\",\"c:a0_0\"],\"h\":[\"c:a0_1\"]}");
  n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "c:hDDD,cw,up,fy*,live,c:hAAA,c:hBBB*"), "old position keys read as the catalogs that have them now");
  CHECK(strstr(store_get("homeLayout", ""), "c:hDDD") && !strstr(store_get("homeLayout", ""), "c:a"), "and saved again in the stable keys");
  n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "c:hDDD,cw,up,fy*,live,c:hAAA,c:hBBB*"), "the same order the next time");
  def(0, "hAAA", "a1_0", "movie", "Popular"); def(3, "hDDD", "a3_0", "movie", "Other"); /* (an addon installed before them: positions shift, keys do not) */
  n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "c:hDDD,cw,up,fy*,live,c:hAAA,c:hBBB*"), "an addon installed elsewhere moves no saved row");
  store_set("homeLayout", "not json"); n = home_slots(s, 10, D, 4, 1); CHECK(n == 7 && !strcmp(s[0].key, "cw"), "a broken layout: the default order");
  store_set("homeLayout", "{\"o\":[\"cw\",\"fy\",\"up\",\"live\"],\"h\":[]}"); n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "cw,fy,up,live,c:hAAA,c:hBBB,c:hDDD"), "For you turned on and moved: shown where it was put");
  store_set("homeLayout", "{\"o\":[\"cw\",\"fy\",\"up\"],\"h\":[\"fy\"]}"); n = home_slots(s, 10, D, 4, 1); CHECK(!strcmp(order(s, n), "cw,fy*,live,c:hAAA,c:hBBB,c:hDDD,up"), "For you turned off again (the rows not saved follow it, as any row)");
  if (fails) printf("%d of %d checks failed\n", fails, checks); else printf("all ok (%d checks)\n", checks);
  return fails != 0; }
