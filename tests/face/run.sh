#!/bin/bash
# tests/face/run.sh : the profile faces (src/ui/face.c): every character draws, inside its disc, in a few dozen shapes
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; mkdir -p "$ROOT/build"
cc -std=c11 -DSB_MAC -Wall -Wextra -Werror -Wno-unused-parameter -O1 -g ${SB_ASAN:+-fsanitize=address,undefined} \
  -I"$ROOT/src" "$ROOT/tests/face/test_face.c" "$ROOT/src/ui/face.c" -lm -o "$ROOT/build/face_test"
"$ROOT/build/face_test"
