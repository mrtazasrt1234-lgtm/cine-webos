#!/bin/bash
# Publish a Cine release on GitHub:  tools/publish.sh VERSION "what changed"
# Sets the version (pkg/appinfo.json), builds the IPK (tools/package.sh, keys from ~/origin-build/keys.env) and makes
# the GitHub release v<VERSION> with com.cinechan.cine_<VERSION>_arm.ipk attached. Cine's updater (src/core/update.c)
# reads that release list: TVs offer the new version in Settings > About.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VER="${1:?usage: tools/publish.sh VERSION \"notes\"}"; NOTES="${2:-Cine $VER}"
[[ "$VER" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "VERSION is x.y.z"; exit 1; }
sed -i '' -e "s/\"version\": \"[0-9.]*\"/\"version\": \"$VER\"/" "$ROOT/pkg/appinfo.json"
"$ROOT/tools/package.sh"
IPK="$ROOT/dist/com.cinechan.cine_${VER}_arm.ipk"
[ -f "$IPK" ] || { echo "no $IPK"; exit 1; }
git -C "$ROOT" add pkg/appinfo.json && git -C "$ROOT" commit -q -m "Cine $VER" || true
git -C "$ROOT" push -q
(cd "$ROOT" && gh release create "v$VER" "$IPK" --title "Cine $VER" --notes "$NOTES")
# the Homebrew Channel repository (gh-pages, GitHub Pages): the new version listed, where TVs in Developer Mode update from
SITE="$(mktemp -d)"; trap 'git -C "$ROOT" worktree remove --force "$SITE" 2>/dev/null || true' EXIT
git -C "$ROOT" fetch -q origin gh-pages && git -C "$ROOT" worktree add -q "$SITE" origin/gh-pages
python3 "$ROOT/tools/hbrepo.py" "$SITE" "$VER" "$(shasum -a 256 "$IPK" | cut -d' ' -f1)"
(cd "$SITE" && git add -A && git commit -q -m "Homebrew Channel repository: Cine $VER" && git push -q origin HEAD:gh-pages)
