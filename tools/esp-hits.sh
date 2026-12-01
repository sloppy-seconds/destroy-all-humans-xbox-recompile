#!/usr/bin/env bash
# Print guest esp at EVERY hit of the Direct3D_CreateDevice call site, plus every
# entry to its caller, to see whether esp is bad from the first invocation or
# degrades over successive ones.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
timeout 200 gdb -batch ./build/dah_recomp \
  -ex "set disable-randomization off" \
  -ex "break entry" -ex run \
  -ex "break recomp_0022.c:1887" \
  -ex "commands 2" -ex "silent" \
      -ex "printf \"site esp=0x%x\n\", (unsigned long)g_esp" -ex "continue" -ex "end" \
  -ex "break Direct3D_CreateDevice" \
  -ex "commands 3" -ex "silent" \
      -ex "printf \"CALLED esp=0x%x\n\", (unsigned long)g_esp" -ex "continue" -ex "end" \
  -ex "continue"
echo "DONE rc=$?"
