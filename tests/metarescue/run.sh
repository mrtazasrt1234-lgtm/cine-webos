#!/bin/bash
# tests/metarescue/run.sh : a title page's metadata (the addons in turn, Cinemeta's rescue) with a stubbed network (Mac)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build/metarescue"
OUT="$ROOT/build/metarescue"
# the metadata section of stremio.c as it is, compiled against the stubs
awk '/^\/\* ---- metadata cache/{on=1} /^\/\* ---- library/{on=0} on' "$ROOT/src/core/stremio.c" > "$OUT/meta-section.inc"
cc -std=c11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -Wno-deprecated-declarations -g -fsanitize=address,undefined -fno-sanitize-recover=all \
  -I"$OUT" -I"$ROOT/src" -I"$ROOT/third_party/cjson" "$ROOT/tests/metarescue/test.c" "$ROOT/third_party/cjson/cJSON.c" -o "$OUT/test"
"$OUT/test"
