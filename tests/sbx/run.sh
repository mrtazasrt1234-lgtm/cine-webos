#!/bin/bash
# tests/sbx/run.sh : the account entries' codec (src/core/sbx.c) and the random source (src/core/sbrand.c)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -Wno-deprecated-declarations -O2 ${SB_ASAN:+-fsanitize=address,undefined} \
  -I"$ROOT/tests/sbx/stub" -I"$ROOT/src" -I"$ROOT/third_party/cjson" -I"$ROOT/third_party/crypto" \
  "$ROOT/tests/sbx/test_sbx.c" "$ROOT/src/core/sbx.c" "$ROOT/src/core/sbrand.c" "$ROOT/third_party/cjson/cJSON.c" \
  "$ROOT/third_party/crypto/sbcrypto.c" "$ROOT/third_party/crypto/sha256.c" "$ROOT/third_party/crypto/aes.c" -lz -lm -o "$ROOT/build/sbx_test"
"$ROOT/build/sbx_test"
