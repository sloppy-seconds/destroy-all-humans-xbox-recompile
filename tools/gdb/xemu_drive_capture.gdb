# Persistent ground-truth capture while the game is driven manually to the farm.
#
# Same probe points as xemu_ground_truth_full.gdb, but uncapped and intended to run for minutes while a
# person plays, so the farm transition's allocation pattern can be compared with the recompiler's.
#
# The divergence that motivated this: on hardware the heap span stays pinned at ~43 MB free across the
# boot allocations, while in the recompiler the two boundaries converge until they meet and the farm's
# 10 MB reservation fails. If hardware never converges, the exhaustion we measured is ours, not the
# title's -- and the capacity question becomes a symptom rather than the cause.
#
# Each breakpoint costs a stub round-trip, so this slows the game noticeably. Keep the alloc cap high
# but finite: an unbounded hot breakpoint can make the title unplayable.
set confirm off
set pagination off
target remote localhost:1234

set $heap = (unsigned int *)0x00278E58

break *0x000D8245
commands
  silent
  printf "[GT] trial obtained 0x%08X (%u MB) -> heap %u MB\n", $eax, $eax/0x100000, ($eax-0x1200000)/0x100000
  continue
end

set $k = 0
break *0x000DBAD0
commands
  silent
  set $k = $k + 1
  printf "[GT] ARENA %d: heap %08x..%08x (%u MB) req=%u KB\n", $k, \
    $heap[9], $heap[10], ($heap[10]-$heap[9])/0x100000, $ecx/1024
  continue
end

set $n = 0
break *0x000DBA60
commands
  silent
  set $n = $n + 1
  if $n <= 3000
    printf "[GT] alloc %d req=%u KB free=%u KB lo=%08x hi=%08x\n", $n, $ecx/1024, \
      ($heap[10]-$heap[9])/1024, $heap[9], $heap[10]
  end
  continue
end

continue
