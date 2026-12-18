#!/bin/bash
# tests/homeslots/run.sh : Home's row order rule (src/core/homeslots.c) with the real store
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -Wno-deprecated-declarations -O1 -g ${SB_ASAN:+-fsanitize=address,undefined} \
  -I"$ROOT/tests/profiles/stub" -I"$ROOT/src" -I"$ROOT/third_party/cjson" -include "$ROOT/src/core/net.h" \
  "$ROOT/tests/homeslots/test_homeslots.c" "$ROOT/src/core/homeslots.c" "$ROOT/src/core/store.c" "$ROOT/third_party/cjson/cJSON.c" -lz -lm -lpthread -o "$ROOT/build/homeslots_test"
"$ROOT/build/homeslots_test"
