# Who installs the dispatcher's record-array base, and who is supposed to fill it?
#
# Established before this script (rw2 watchpoint on the block itself, fr2/fe1/sa1 runs):
#   the dispatcher object is guest 0x0025B1D0's partner at 0x811F1100:
#     +0x14 = 8207C800   record-array base   (read at recomp_0021.c loc_000DEBE9 as the res base)
#     +0x1C = 811F1E3C   arena cursor        (same value as "[ALLOC] #6 BAD base arena_cur")
#   The array is NOT filled: record 0 reads plausible only by luck (its +C=0x20 is an allocator
#   link field), and DAH_SKIPALIAS=1 moves to record 1 at 8207C820 with bound=272781C3 --
#   uninitialised sub-block allocator linkage throughout.
#   Order in the log: [ALLOC] #6 grants 8207C800 (line 4545) -> sub_000DA4D0 writes free-list
#   links into it (4745-4758) -> dispatcher base read as 8207C800 (4816) -> loop reads it (4848).
#
# So the base is handed out and then never populated. This script names the writer of +0x14:
# if it is the same allocator path that granted the block, the title expected something else to
# fill the array, and the missing fill is the bug.
#
# Preamble recipe as in watch_arena_b.gdb: randomization off, SIGSEGV passed through (MMIO),
# read g_xbox_mem_offset only after `next`.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $d = (unsigned int *)(g_xbox_mem_offset + 0x811F1100u)
set $n = 0
printf "[DB] dispatcher at host %p (guest 0x811F1100)\n", $d
printf "[DB] at-start: +0=%08x +10=%08x +14=%08x +18=%08x +1C=%08x +20=%08x\n", \
       $d[0], $d[4], $d[5], $d[6], $d[7], $d[8]

# +0x14 is the record-array base. Every write to it, with the stack that made it.
watch -l $d[5]
commands
  silent
  set $n = $n + 1
  printf "[DB] +14 <- %08x  (write %d)\n", $d[5], $n
  bt 6
  continue
end

# Two hardware registers only, so the cursor field is worth the second one: it tells us whether
# base and cursor are installed together by one constructor or by two separate passes.
watch -l $d[7]
commands
  silent
  set $n = $n + 1
  printf "[DB] +1C <- %08x  (write %d)\n", $d[7], $n
  bt 4
  continue
end

continue
printf "\n[DB] run ended after %d writes to the dispatcher's base/cursor\n", $n
