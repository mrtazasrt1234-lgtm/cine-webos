#!/bin/bash
# tests/reports/run.sh: the reports and the relay, end to end on the Mac preview (the hidden window, no TV): the context
# lines, crash reports' context, playback summaries (off by default, on with SB_SUMMARIES_DEV=1 in a development build),
# one a day, the low frame rate summary, the screen saver's log, USB paths, and the subtitle relay (an MP4 through it,
# an error falling back to the file). Needs ffmpeg and python3; makes its own small films; nothing leaves this Mac (the
# app's relay addresses point at a local stand-in, SB_LOGS_RELAY at nowhere). Prints PASS / FAIL per check.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; W="$ROOT/build/reports-test"; mkdir -p "$W/media"
BIN="$ROOT/build/mac/stremioorigin"; [ -x "$BIN" ] || { echo "build the Mac preview first: tools/build.sh mac"; exit 2; }
PASS=0; FAIL=0; ok() { echo "PASS  $1"; PASS=$((PASS + 1)); }; no() { echo "FAIL  $1"; FAIL=$((FAIL + 1)); }
check() { if eval "$2"; then ok "$1"; else no "$1"; fi; }

# the films: 8 s each (a DTS track and a text subtitle track in Matroska; an MP4)
M="$W/media"
if [ ! -f "$M/dts.mkv" ]; then
  printf '1\n00:00:01,000 --> 00:00:04,000\nHello from the test.\n' > "$M/t.srt"
  ffmpeg -v error -y -f lavfi -i testsrc=size=640x360:rate=24 -f lavfi -i sine=frequency=440:sample_rate=48000 -i "$M/t.srt" -t 8 \
    -map 0 -map 1 -map 2 -c:v libx264 -preset ultrafast -c:a dca -strict -2 -ac 2 -c:s srt "$M/dts.mkv" || { echo "ffmpeg failed"; exit 2; }
  ffmpeg -v error -y -f lavfi -i testsrc=size=640x360:rate=24 -f lavfi -i sine=frequency=440:sample_rate=48000 -t 8 -c:v libx264 -preset ultrafast -c:a aac "$M/v.mp4"
  cp "$M/dts.mkv" "$M/willfail.mkv" # (the preview's player fails a name with "fail" in it: the relay's fallback)
fi

# a file server with ranges, and a stand-in for the relay's /m (answers 202, writes what came)
cat > "$W/serve.py" <<'EOF'
import http.server, os, re, sys
root = sys.argv[2]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_HEAD(self): self.go(False)
    def do_GET(self): self.go(True)
    def go(self, body):
        p = os.path.join(root, self.path.lstrip('/').split('?')[0])
        if not os.path.isfile(p): self.send_response(404); self.end_headers(); return
        n = os.path.getsize(p); a, b = 0, n - 1; m = re.match(r'bytes=(\d+)-(\d*)', self.headers.get('Range', ''))
        if m: a = int(m.group(1)); b = int(m.group(2)) if m.group(2) else n - 1
        self.send_response(206 if m else 200); self.send_header('Content-Length', str(b - a + 1)); self.send_header('Accept-Ranges', 'bytes')
        if m: self.send_header('Content-Range', 'bytes %d-%d/%d' % (a, b, n))
        self.end_headers()
        if body:
            with open(p, 'rb') as f: f.seek(a); self.wfile.write(f.read(b - a + 1))
    def do_POST(self):
        n = int(self.headers.get('Content-Length', '0')); b = self.rfile.read(n).decode('utf-8', 'replace')
        with open(sys.argv[3], 'a') as f: f.write('POST %s %s\n%s\n----\n' % (self.path, self.headers.get('X-SB-Platform', ''), b))
        self.send_response(202); self.send_header('Content-Length', '0'); self.end_headers()
http.server.ThreadingHTTPServer(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
EOF
PORT=$((20000 + RANDOM % 20000)); POSTS="$W/posts.txt"; : > "$POSTS"
python3 -I "$W/serve.py" "$PORT" "$M" "$POSTS" & SRV=$!; trap 'kill $SRV 2>/dev/null' EXIT; sleep 1
FILM="http://127.0.0.1:$PORT"; REL="http://localhost:$PORT" # (the relay passes over 127.0.0.1 addresses: a torrent's)

# one run of the preview: run <name> <seconds> [VAR=value ...]
run() { local n="$1" s="$2"; shift 2; local H="$W/home-$n"; mkdir -p "$H"
  env -u SB_SHOW HOME="$H" SB_SKIP_LOGIN=1 SB_PROFSYNC=0 SB_LOGS_RELAY=http://127.0.0.1:1/x SB_ASSETS="$ROOT/assets" "$@" "$BIN" > "$W/$n.log" 2>&1 & local P=$!
  sleep "$s"; kill $P 2>/dev/null; wait $P 2>/dev/null; }
state() { echo "$W/home-$1/Library/Application Support/StremioOrigin/state.json"; }
seed() { python3 -I -c "import json,sys;p=sys.argv[1];d=json.load(open(p));d[sys.argv[2]]=sys.argv[3];json.dump(d,open(p,'w'))" "$(state "$1")" "$2" "$3"; }
fresh() { rm -rf "$W/home-$1"; } # (each case starts with no settings)
DEVM=(SB_STATS_M="http://127.0.0.1:$PORT/m" SB_CRASH_DEV=1 SB_STATS_DELAY=12)
DTSRUN=(SB_VID_AUDIO=DTS:eng:2 SB_VID_NODTS=1 SB_DTS_CONVERT=1 SB_SCRIPT=1100:back SB_PLAY="$FILM/dts.mkv" SB_PLAY_ID=tt0000009 SB_PLAY_TITLE=Test)

echo "== the context lines (a converted film)"
fresh ctx; run ctx 30 "${DEVM[@]}" "${DTSRUN[@]}"
for t in tv sink audio picture usb storage conv playing film; do check "a [ctx] $t line" "grep -q '^\[ctx\] $t ' '$W/ctx.log'"; done
check "the film line says what became of DTS" "grep -q 'dts/truehd in the file, converted here' '$W/ctx.log'"
check "the info line says DTS → AC3" "grep -q 'DTS → AC3' '$W/ctx.log'"

echo "== device reports switched off"
: > "$POSTS"; fresh off; run off 22 "${DEVM[@]}"; seed off crashReports false; run off 40 "${DEVM[@]}" "${DTSRUN[@]}"
check "no notice" "! grep -q 'notice shown' '$W/off.log'"
check "switched off: nothing kept or sent" "! grep -q '\[stats\]' '$W/off.log' && [ ! -s '$POSTS' ]"

echo "== device reports on (the default)"
: > "$POSTS"; fresh on; run on 22 SB_SUMMARIES_DEV=1 "${DEVM[@]}"
check "no notice: the switch in Settings is all (the owner)" "! grep -q 'notice shown' '$W/on.log'"
run on 45 SB_SUMMARIES_DEV=1 "${DEVM[@]}" "${DTSRUN[@]}"
check "the film's device report kept and sent (202)" "grep -q 'device report: 202' '$W/on.log'"
check "11 lines in it" "[ \$(awk '/^POST/{f=1;next} /^----/{f=0} f' '$POSTS' | grep -c .) -eq 11 ]"
check "nothing personal: no title, no address" "! grep -q -E 'Test|127.0.0.1|http' <(awk '/^POST/{f=1;next} /^----/{f=0} f' '$POSTS')"
run on 45 SB_SUMMARIES_DEV=1 "${DEVM[@]}" "${DTSRUN[@]}"
check "one a day: a second film sends nothing" "[ \$(grep -c '^POST' '$POSTS') -eq 1 ]"

echo "== a low frame rate in the menus"
run on 100 SB_SUMMARIES_DEV=1 "${DEVM[@]}" SB_PERF_FAKE_FPS=12
check "seen after 10 s" "grep -q 'low frame rate on home' '$W/on.log'"
check "its own summary, beyond the day's" "[ \$(grep -c '^POST' '$POSTS') -eq 2 ] && grep -q 'low runs 1' '$POSTS'"
check "a summary from the menus still has the TV's lines" "awk '/^POST/{n++} n==2' '$POSTS' | grep -q '^tv maxRes=' && awk '/^POST/{n++} n==2' '$POSTS' | grep -q '^picture '"

echo "== a hiccup (under 35 fps, then back up)"
: > "$POSTS"; fresh hic; run hic 22 "${DEVM[@]}"; run hic 75 "${DEVM[@]}" SB_PERF_FAKE_DIP=45:3:22
check "a hiccup in the menus seen" "grep -q 'a hiccup: 22 fps at the lowest, 3 s, home' '$W/hic.log'"
check "its report sent, with the lowest, how long and where" "grep -q 'hiccups under 35 fps: 1 in menus, 0 in films, the worst 22 fps for 3 s on home' '$POSTS'"
check "every line under 300 characters" "! awk '/^POST/{f=1;next} /^----/{f=0} f && length > 306' '$POSTS' | grep -q ."
: > "$POSTS"; fresh hf; run hf 22 "${DEVM[@]}"; run hf 100 "${DEVM[@]}" SB_SCRIPT=3600:back SB_PLAY="$FILM/dts.mkv" SB_PLAY_ID=tt0000009 SB_PLAY_TITLE=Test SB_PERF_FAKE_DIP=36:3:20 # (no conversion: the preview's film runs on; it closes well after the dip)
check "a hiccup in a film counted, nothing kept while it played" "grep -q 'a hiccup: 20 fps at the lowest, 3 s, in a film' '$W/hf.log'"
check "the film's report carries it" "grep -q -E '[0-9]+ in menus, 1 in films' '$POSTS'" # (a real dip back on Home on a busy Mac may add one in menus)
echo "== a crash's report carries the context"
fresh cr; run cr 40 SB_CRASH_DEV=1 SB_CRASH_AT=1400 "${DTSRUN[@]}"; run cr 10 SB_CRASH_DEV=1
P="$W/home-cr/Library/Application Support/StremioOrigin/crash/pending.txt"
check "a report kept" "[ -s '$P' ]"
for t in tv audio usb storage playing; do check "it carries [ctx] $t" "grep -q '\[ctx\] $t ' '$P'"; done

echo "== the screen saver's log"
fresh ss; run ss 12; seed ss ssDelay 0.3; run ss 75 SB_SCRIPT=2900:down
check "on, after how long idle" "grep -q '\[screensaver\] on (.*after .* s idle' '$W/ss.log'"
check "off, and what ended it" "grep -q '\[screensaver\] off after .* s: a key' '$W/ss.log'"

echo "== USB paths"
mkdir -p "$W/usb/drive"; fresh usb; run usb 12 SB_USB_DIR="$W/usb/drive"
check "the drive's path in the usb line" "grep -q '^\[ctx\] usb .* at .*/usb/drive' '$W/usb.log'"
check "what was seen there" "grep -q 'seen: .*the drive in use' '$W/usb.log'"

echo "== the subtitle relay"
fresh rl; run rl 15 SB_RELAY=1 SB_VID_PULL=2 SB_PLAY="$REL/v.mp4" SB_PLAY_ID=tt0000009 SB_PLAY_TITLE=MP4
check "an MP4 passes whole" "grep -q 'pull: $(python3 -c "import os;print(round(os.path.getsize('$M/v.mp4')/1e6,1))") MB read through /s/' '$W/rl.log'"
check "its subtitle reading left alone (not Matroska)" "grep -q 'notmkv' '$W/rl.log'"
fresh rm; run rm 20 SB_RELAY=1 SB_VID_PULL=2 SB_MKV_NOINDEX=1 SB_PLAY="$REL/dts.mkv" SB_PLAY_ID=tt0000009 SB_PLAY_TITLE=MKV # (a file without a subtitle index: where the relay matters)
check "a Matroska film's subtitles from its own bytes" "grep -q 'subtitles from the TV.s own bytes' '$W/rm.log'"
check "no reading of its own beside the film" "! grep -q 'reading near the playhead itself' '$W/rm.log'"
fresh rf; run rf 15 SB_RELAY=1 SB_PLAY="$REL/willfail.mkv" SB_PLAY_ID=tt0000009 SB_PLAY_TITLE=F
check "an error through the relay: the file straight" "grep -q 'error through the relay: the file straight' '$W/rf.log'"

echo; echo "reports: $PASS passed, $FAIL failed"; [ $FAIL -eq 0 ]
