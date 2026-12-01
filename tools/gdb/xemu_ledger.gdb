# Ground-truth allocation ledger from xemu, with the size read correctly.
#
# The previous attempt (xemu_drive_capture.gdb) read $ecx for the requested size. That was wrong: the
# recompiler's own probe, dah_arena_call in recomp_manual.c, takes the size from [esp+8] -- the first
# stack-pushed argument -- and ecx is something else entirely at that point. The result was 47
# identical ~2424 KB requests, which is obviously not a real ledger and threw away a full drive.
#
# What we know already, from the monitor time series (tools/monitor_poll.py):
#   hardware  heap 0x814f8000..0x83fe0000 (42 MB); free 24.34 MB at menu, bottoms at 9.72 MB at the
#             farm, and the level runs fine.
#   ours      heap 0x81000000..0x82de0000 (30 MB); free bottoms at 6.34 MB and the 10 MB arena fails.
# The open question this answers: hardware settles at 9.72 MB free yet our arena asks for 10 MB, so
# either the hardware request is smaller or it is served from the ~18 MB outside the heap. Only the
# per-request sizes can say which.
#
# Cursors are +0x2C/+0x30 of the heap MEM32(0x250A9C) names -- 0x278E84 / 0x278E88 -- matching
# DAH_HEAP_LOW / DAH_HEAP_HIGH in the recompiler, so the two ledgers are directly comparable.
#
# Only ONE breakpoint this time, and it fires ~47 times, so the title stays playable enough to drive.
set confirm off
set pagination off
target remote localhost:1234

set $lo = *(unsigned int *)0x00278E84
set $hi = *(unsigned int *)0x00278E88

set $n = 0
break *0x000DBA60
commands
  silent
  set $n = $n + 1
  set $want = *(unsigned int *)($esp + 8)
  set $lo = *(unsigned int *)0x00278E84
  set $hi = *(unsigned int *)0x00278E88
  set $free = ($hi > $lo) ? ($hi - $lo) : 0
  printf "[L] %2d want=%7u KB free=%7u KB ret=%08x %s\n", $n, $want/1024, $free/1024, \
    *(unsigned int *)$esp, ($want > $free) ? "<< WONT FIT" : ""
  continue
end

continue
