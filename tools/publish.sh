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
gh release create "v$VER" "$IPK" --repo "$(git -C "$ROOT" remote get-url origin)" --title "Cine $VER" --notes "$NOTES"
