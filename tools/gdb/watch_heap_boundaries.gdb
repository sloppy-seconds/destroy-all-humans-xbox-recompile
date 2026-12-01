# Does the heap's low boundary move DOWN before the farm arena peeks it?
#
# Established (docs/arena-double-booking.md):
#   sub_000D9A10 -- the arena's entry -- is a PEEK, not an allocator:
#       if (flag) return MEM32(ecx + 8);   else return MEM32(ecx + 0xC);
#   It advances nothing, so the arena never removes its 10 MB from the heap's accounting.
#   sub_000D99A0 -- the page allocator's entry -- DOES advance one of the same two fields.
#   Both are reached as ecx = MEM32(0x250A9C) + 0x24, i.e. the sub-object at heap+0x24.
#
# So the two fields are:
#   heap + 0x2C  (sub +8)   low boundary, bumped upward
#   heap + 0x30  (sub +0xC) high boundary, bumped downward
# and the earlier heap dump is consistent: +2C was 0x81E99000, +30 was 0x82603000.
#
# The unreconciled point: the page allocator had grants at 0x81E98000 while the farm arena peeked
# 0x81DFA000 -- LOWER. Two possibilities, and they need different fixes:
#   (a) the low boundary moved DOWN at some point (a reset, or a free returning space), so the arena
#       legitimately peeked a lower value and the page allocator's earlier grants are unrelated;
#   (b) the low boundary only moves up, in which case the arena peeked a value that was already
#       consumed, and the peek itself is the bug in the strongest sense.
#
# Watching both fields with a backtrace answers which, and also shows who else writes them.
#
# Preamble recipe as in watch_arena_b.gdb: gdb's own fork inherits the parent environment, so the
# runner's exports are already in place.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $heap = (unsigned int *)(g_xbox_mem_offset + 0x00278E58u)
printf "[HB] heap 0x00278E58 at host %p\n", $heap
printf "[HB] at-start: +24=%08x +28=%08x +2C=%08x +30=%08x\n", $heap[9], $heap[10], $heap[11], $heap[12]
printf "[HB] global MEM32(0x250A9C) = %08x\n", *(unsigned int *)(g_xbox_mem_offset + 0x00250A9Cu)

set $low  = (unsigned int *)(g_xbox_mem_offset + 0x00278E84u)
set $high = (unsigned int *)(g_xbox_mem_offset + 0x00278E88u)
set $n = 0

watch -l $low[0]
commands
  silent
  set $n = $n + 1
  printf "[LOW] -> %08x   (write %d)\n", $low[0], $n
  bt 4
  continue
end

watch -l $high[0]
commands
  silent
  printf "[HIGH] -> %08x\n", $high[0]
  bt 4
  continue
end

continue
printf "\n[HB] run ended after %d low-boundary writes\n", $n
