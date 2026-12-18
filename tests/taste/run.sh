#!/bin/bash
# tests/taste/run.sh : Taste's engine and moments on fixed histories (src/core/tastegraph.c, src/core/tastectx.c).
#   SB_TASTE_REPLAY=<state.json> also replays that library's history (ours against the baseline); SB_TASTE_LIVE=1 with
#   TMDB_API_KEY fetches the facts it lacks (kept in build/taste-replay-graph.json)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"; cd "$ROOT"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -O2 -g ${SB_ASAN:+-fsanitize=address,undefined} \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/taste/test_taste.c" "$ROOT/src/core/tastegraph.c" "$ROOT/src/core/tastectx.c" "$ROOT/third_party/cjson/cJSON.c" -lcurl -lm -lpthread -o "$ROOT/build/taste_test"
"$ROOT/build/taste_test"
# every language's words against their places (the Mac build: SB_TASTE_FIT)
if [ -x build/mac/stremioorigin ]; then SB_TASTE_FIT=1 SB_ASSETS=assets SB_SKIP_LOGIN=1 SB_ALARM=60 build/mac/stremioorigin 2>&1 | grep "\[fit\] Taste"; [ "${PIPESTATUS[0]}" = 0 ] || exit 1; else echo "fit: no Mac build, skipped"; fi
