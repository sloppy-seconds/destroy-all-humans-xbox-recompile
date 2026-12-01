#!/usr/bin/env bash
# Walk the Direct3D_CreateDevice call chain, outermost first, and report guest
# esp at each function's first entry. The first one that is already outside the
# stack region (0x780000..0xf7fff0) localises where esp went bad.
cd /var/home/paul/Projects/agents/dah/my_xbox_game || exit 1
for fn in sub_0006B790 sub_000DAAE0 sub_000DB610 sub_0005A2F0 \
          sub_000E32D0 sub_000E9800 sub_000E1300 sub_000E0D40 sub_000E06F0; do
  v=$(timeout 120 gdb -batch ./build/dah_recomp \
        -ex "set disable-randomization off" \
        -ex "break entry" -ex run \
        -ex "break $fn" -ex continue \
        -ex "printf \"0x%x\", (unsigned long)g_esp" \
        -ex kill 2>/dev/null | grep -oE '0x[0-9a-f]+$' | tail -1)
  case "$v" in
    0x7[89a-f]*|0x[89a-f]*|0xf[0-7]*) verdict="ok" ;;
    *) verdict="BAD (outside stack)" ;;
  esac
  printf "%-18s esp=%-12s %s\n" "$fn" "${v:-none}" "$verdict"
done
