#!/usr/bin/env bash
# Find the first milestone at which guest esp has already left the stack region.
# `set disable-randomization off` is mandatory: gdb's default ASLR disabling
# changes where the toolkit maps guest memory and produces crashes that do not
# happen in a normal run.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
for fn in XInitDevices Direct3D_CreateDevice D3D_EnumAdapterModes; do
  echo "=== $fn ==="
  timeout 120 gdb -batch ./build/dah_recomp \
    -ex "set disable-randomization off" \
    -ex "break entry" -ex "run" \
    -ex "break $fn" -ex "continue" \
    -ex "printf \"esp=0x%x\\n\", (unsigned long)g_esp" \
    -ex "kill" 2>/dev/null | grep -E "esp=|Breakpoint [0-9]+, $fn"
done
