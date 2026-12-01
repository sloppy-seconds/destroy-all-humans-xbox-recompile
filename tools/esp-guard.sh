#!/usr/bin/env bash
# Catch the exact instruction that moves guest esp out of the stack region.
# g_esp is a __thread global and the generated code writes it on every push/pop,
# so this may be too slow -- the point of the run is to find out.
# `set disable-randomization off` is mandatory on this runtime.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
timeout 420 gdb -batch ./build/dah_recomp \
  -ex "set disable-randomization off" \
  -ex "break entry" -ex run \
  -ex "watch -l g_esp if g_esp < 0x780000 || g_esp > 0xf7fff0" \
  -ex "continue" \
  -ex "printf \"ESPOUT=0x%x\n\", (unsigned long)g_esp" \
  -ex "bt 10" \
  -ex "kill"
echo "DONE rc=$?"
