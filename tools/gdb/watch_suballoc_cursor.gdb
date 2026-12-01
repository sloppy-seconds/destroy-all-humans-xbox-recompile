# Who positions the sub-allocator inside carve block #6?
#
# Established (dc1/bm1/bm2 runs, bottom-up placement):
#   farm arena descriptor 0x0025E7EC: granule 0x800, 5120 units, base 0x81DFA800, shift 11,
#     mask 0x7FF, bitmap 0x81DFA000, +18 = 0025B1D0 (the FINISH-READY handover object).
#   The carve assigns block #6 = 0x8207C800..0x820A8800 (granules 1284..1371) and installs it
#     as the dispatcher's record-array base (recomp_0021.c:17673, MEM32(edx+0x14)=ebx).
#   A second allocator, descriptor 0x0025E45C, is a bump allocator that shares the SAME bitmap
#     (+04 = 0x81DFA000) and has its own cursor and limit:
#        +08 = 8207D000   limit  (exactly the end of granule 1284)
#        +0C = 8207C808 -> 8207C834   cursor, INSIDE carve block #6
#        +10 = 0000089C -> 00000870   remaining, shrinking by 0x2C per grant
#   Log order: carve block #6 assigned (~line 4472) BEFORE the sub-allocator's grants (~4745).
#   The sub-allocator's block headers were watched landing on 8207C808/+0C (rw2 hits 15-17),
#   which is exactly what the resource loop then misreads as record fields.
#
# So the sub-allocator is the intruder, but something had to SET its cursor to 0x8207C808.
# This names it. If it is the same routine that granted carve block #6, the arena handed the
# same granule to two owners and the fix is in the grant path. If it is a package-load routine
# writing a loaded pointer, the farm's data describes a region the carve had already taken --
# a load-address problem, not an allocator problem.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $s = (unsigned int *)(g_xbox_mem_offset + 0x0025E45Cu)
set $n = 0
printf "[SA] sub-allocator at host %p (guest 0x0025E45C)\n", $s
printf "[SA] at-start: +0=%08x +4=%08x +8=%08x +C=%08x +10=%08x\n", \
       $s[0], $s[1], $s[2], $s[3], $s[4]

watch -l $s[3] if $s[3] >= 0x8207C000 && $s[3] < 0x8207D100 && $n < 8
commands
  silent
  set $n = $n + 1
  printf "[SA] +0C cursor <- %08x  (write %d)\n", $s[3], $n
  bt 6
  continue
end

watch -l $s[2] if $s[2] >= 0x8207C000 && $s[2] < 0x8207D100 && $n < 8
commands
  silent
  set $n = $n + 1
  printf "[SA] +08 limit  <- %08x  (write %d)\n", $s[2], $n
  bt 5
  continue
end

continue
printf "\n[SA] run ended after %d writes to the sub-allocator's cursor/limit\n", $n
