#!/bin/bash
# tests/addonq/run.sh : an addon address with a query after /manifest.json (#107), the real addons.c (Mac)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -g -fsanitize=address,undefined -I"$ROOT/src" -I"$ROOT/third_party/cjson" "$ROOT/tests/addonq/test.c" "$ROOT/third_party/cjson/cJSON.c" -o "$ROOT/build/addonq_test"
"$ROOT/build/addonq_test"
