# Who writes the arbitration page, and with what?
#
# Established (pg1): the block allocator (0025E7EC) and the page allocator (0025E45C) were handed
# the SAME farm span deliberately -- 0025E45C+04 (its base, written only by the initialiser
# sub_000DA2E0) is 0x81DFA000, which is exactly 0025E7EC+14. So the page at 0x81DFA000 is the
# structure they are meant to arbitrate through, and they are failing to: page-allocator grant
# #510 (0x8207C000..0x8207D000) lands on carve block #6 (0x8207C800), the dispatcher's record array.
#
# The page reads all-ones before any grant, so "all free" under a memset-to-0xFF constructor is the
# working guess -- but the encoding is NOT established (non-zero bytes stop at 388 while words 0-40
# are all-ones). So do not interpret; just record every write and its author. That is the difference
# between "the bitmap is wrong" and "nobody ever marked the page".
#
# Granule 1284 = (0x8207C800 - 0x81DFA800) / 0x800. Under 1-bit-per-granule-in-words that is
# word 40 = 0x81DFA0A0; granule 1283 is word 39 = 0x81DFA09C. Watch both. If a grant clears a bit
# there, the marking exists and the other side is ignoring it. If nothing ever writes these words,
# the marking does not exist at all -- which would be the defect, in one line.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $bm = (unsigned int *)(g_xbox_mem_offset + 0x81DFA000u)
set $n = 0
set $m = 0
printf "[ARB] arbitration page at host %p (guest 0x81DFA000)\n", $bm
printf "[ARB] at-start: word39=%08x word40=%08x word0=%08x\n", $bm[39], $bm[40], $bm[0]

# Encoding is now established from the first run: 0 = free, 1 = used, and sub_0019F390 ORs bits in
# as it grants (observed 0 -> 1 -> 3 -> 7 -> f -> 1f -> 3f -> 7f on word39), while sub_000D51D0
# (memset from the ctor sub_0019F250) zeroes the page at construction. So this is a plain
# 1-bit-per-granule word array after all, and the earlier "all-ones = all free" guess was wrong --
# the all-ones readings were taken AFTER grants, not before.
#
# word39 covers granules 1248..1279 (block #5's tail). word40 covers 1280..1311, which contains
# granule 1284 = 0x8207C800, the dispatcher's record array. The decisive question is whether word40
# is EVER written: if the block allocator marks granules up to 1283 and never touches 1284, then
# the arena handed out granule 1284 without marking it used, and the page allocator was entitled to
# take it. word39 is capped because it is written constantly; word40 is printed in full.
watch -l $bm[40]
commands
  silent
  set $n = $n + 1
  printf "[ARB40] word40 -> %08x   (write %d)\n", $bm[40], $n
  bt 4
  continue
end

watch -l $bm[39]
commands
  silent
  set $m = $m + 1
  if $m <= 12
    printf "[ARB39] word39 -> %08x   (write %d)\n", $bm[39], $m
    bt 3
  end
  continue
end

continue
printf "\n[ARB] run ended: %d writes to word40 (granule 1284), %d to word39\n", $n, $m
