#!/bin/bash
# tests/proftrakt/run.sh : profiles and Trakt together (real store, profiles, sync, carrier, scrobbler)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -D_GNU_SOURCE -DSB_TEST_CLOCK -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -O1 -g ${SB_ASAN:+-fsanitize=address,undefined} \
  -I"$ROOT/tests/profiles/stub" -I"$ROOT/tests/sbx/stub" -I"$ROOT/src" -I"$ROOT/third_party/cjson" -I"$ROOT/third_party/crypto" -include "$ROOT/src/core/net.h" \
  "$ROOT/tests/proftrakt/test_proftrakt.c" "$ROOT/src/core/store.c" "$ROOT/src/core/profiles.c" "$ROOT/src/core/profsync.c" "$ROOT/src/core/profcarry.c" "$ROOT/src/core/scrobble.c" \
  "$ROOT/src/core/sbx.c" "$ROOT/src/core/sbrand.c" "$ROOT/third_party/cjson/cJSON.c" "$ROOT/third_party/crypto/sbcrypto.c" "$ROOT/third_party/crypto/aes.c" "$ROOT/third_party/crypto/sha256.c" -lz -lm -lpthread -o "$ROOT/build/proftrakt_test"
"$ROOT/build/proftrakt_test"
