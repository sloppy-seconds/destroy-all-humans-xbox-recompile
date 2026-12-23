# tools/farm_run.sh OUT ROUTE SECS [ENV=VAL...]: a farm run from a scratch copy of the saves (never the real ones),
# with the unlock + place eval chunks from /var/tmp/dah-eval/ (game-derived Lua: kept out of the repo).
cd /var/home/paul/Projects/agents/dah/my_xbox_game
OUT=$1; ROUTE=$2; SECS=$3; shift 3
SV=$OUT.saves; rm -rf $SV $OUT; mkdir -p $OUT; cp -r ~/.local/share/SloppySeconds/DestroyAllHumans/saves $SV
env -u WAYLAND_DISPLAY -u DISPLAY DAH_SAVE_DIR=$SV RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 RECOMP_MISSING_FILES=1 DAH_INTRO=0 DAH_ROUTE=$ROUTE DAH_LUA_EVAL="3400:/var/tmp/dah-eval/unlock_all.lua;3600:/var/tmp/dah-eval/pk_place.lua" "$@" timeout $SECS ./build/dah_recomp > $OUT/log 2>&1
echo "warnings: $(grep -c '^Warning:' $OUT/log)"
