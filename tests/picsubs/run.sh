#!/bin/bash
# Picture subtitles: the decoders in libsbdts (pictures, places, colours, times, caps, fuzzing) and core/picsubs.c
# (timelines, chains, ends, seeks, track changes, giving up, caps). Needs build/mac/libsbdts.dylib (tools/build-ffmpeg.sh mac).
set -e; cd "$(dirname "$0")/../.."; O="${TMPDIR:-/tmp}/sb-picsubs"; mkdir -p "$O"
cc -std=c11 -g -O1 -fsanitize=address,undefined -Isrc -Itests/picsubs tests/picsubs/test_dec.c tests/picsubs/fixtures.c -o "$O/test_dec"
cc -std=c11 -g -O1 -fsanitize=address,undefined -D_GNU_SOURCE -Itests/picsubs/fakesdl -Isrc -Itests/picsubs tests/picsubs/test_engine.c tests/picsubs/fixtures.c src/core/picsubs.c -lpthread -o "$O/test_engine"
"$O/test_dec" build/mac/libsbdts.dylib 2>&1 | grep -E '^(FAIL|\[fuzz\]|picsubs)'
PICSUBS_LIB_DIR=build/mac/ "$O/test_engine" 2>&1 | grep -E '^(FAIL|picsubs)'
