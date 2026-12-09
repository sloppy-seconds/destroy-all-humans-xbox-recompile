#!/usr/bin/env bash
# The VM differential test (docs/lua-vm-validation.md, part 1c): the test chunks in
# tests/ on stock Lua 4.0 (build.sh) and on the recompiled VM inside the game
# (src/dah_lua_selftest.c, DAH_LUA_SELFTEST), then a diff of the two outputs.
#
#   tools/lua4_native_harness/run.sh        outputs and diff in build/lua_selftest/
#
# The game is started headless and exits by itself right after its first lua_open
# (about a second); the 60 s timeout only guards against a hang.
set -uo pipefail
PROJ=$(cd "$(dirname "$0")/../.." && pwd)
T=$PROJ/tools/lua4_native_harness/tests
OUT=$PROJ/build/lua_selftest
mkdir -p "$OUT"
[ -x "$PROJ/build/lua4_native/lua4_harness" ] || "$PROJ/tools/lua4_native_harness/build.sh" >/dev/null
"$PROJ/tools/lua4_native_harness/build.sh" >/dev/null   # cheap; picks up patch changes
GAME=1 "$PROJ/tools/lua4_native_harness/build.sh" >/dev/null
tests=$(cd "$T" && ls [0-9][0-9]_*.lua | grep -v -e '^00_prelude' -e '^99_postlude')
(cd "$T" && "$PROJ/build/lua4_native/lua4_harness" 00_prelude.lua 99_postlude.lua $tests) \
  >"$OUT/native.txt" 2>"$OUT/native.stderr"
(cd "$T" && "$PROJ/build/lua4_native_game/lua4_harness" 00_prelude.lua 99_postlude.lua $tests) \
  >"$OUT/native_game.txt" 2>"$OUT/native_game.stderr"
cd "$PROJ" || exit 1
timeout 60 env XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 SDL_VIDEODRIVER=wayland \
  SDL_ASSERT=ignore DAH_GPU_SDL3=1 RECOMP_HEADLESS=1 RECOMP_VBLANK=immediate DAH_INTRO=0 \
  DAH_LUA_SELFTEST="$T" DAH_LUA_SELFTEST_OUT="$OUT/recomp.txt" \
  ./build/dah_recomp >"$OUT/game.log" 2>&1 </dev/null
echo "game exit=$? ($(grep -c '^\[lua-selftest\] done' "$OUT/game.log") selftest run)"
grep '^\[lua-selftest\]' "$OUT/game.log" | head -3
grep '^\[lua-selftest\].*postlude status' "$OUT/game.log"
diff "$OUT/native.txt" "$OUT/recomp.txt" >"$OUT/diff.txt"
echo "tests: $(grep -c '^==' "$OUT/native.txt") native, $(grep -c '^==' "$OUT/recomp.txt") recompiled"
echo "output lines: $(grep -vc '^==' "$OUT/native.txt") native, $(grep -vc '^==' "$OUT/recomp.txt") recompiled"
echo "differing lines: $(grep -c '^<' "$OUT/diff.txt")   (diff in $OUT/diff.txt)"
diff "$OUT/native_game.txt" "$OUT/recomp.txt" >"$OUT/diff_game.txt"
echo "game-configured native vs recompiled: $(grep -c '^<' "$OUT/diff_game.txt") differing lines   (diff in $OUT/diff_game.txt)"
