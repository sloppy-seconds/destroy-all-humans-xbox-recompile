#!/bin/bash
# The game as a static site (issue 056; the distribution model of issue 028): the page,
# the wasm build and the service worker that makes GitHub Pages cross-origin isolated.
# No game data: each player brings their own disc (a folder or an .iso) and saves.
#
#   WEB=1 tools/wasm_boot_build.sh     # the wasm, first
#   tools/web_static_build.sh          # -> build/web-static, ready to publish as is
#
# Test it locally (no COOP/COEP headers, as on Pages; the service worker adds them):
#   cd build/web-static && npx http-server -S ...   (HTTPS, or localhost)
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=build/web-static
[ -f build/wasm-web/dah.wasm ] || { echo "no build/wasm-web: run WEB=1 tools/wasm_boot_build.sh first"; exit 1; }
rm -rf "$OUT"
( cd web/render && npx vite build --base ./ --outDir ../../$OUT --emptyOutDir 2>&1 | grep -v "^$" | tail -5 )
mkdir -p "$OUT/wasm"
cp build/wasm-web/dah.js build/wasm-web/dah.wasm "$OUT/wasm/"
touch "$OUT/.nojekyll"    # Pages: serve files as they are
# Nothing from the disc may ever be in here.
if find "$OUT" -iname "*.xbe" -o -iname "*.bik" -o -iname "*.xbx" | grep -q .; then
  echo "game data found in $OUT: refusing"; exit 1
fi
du -sh "$OUT"; find "$OUT" -type f | sort
