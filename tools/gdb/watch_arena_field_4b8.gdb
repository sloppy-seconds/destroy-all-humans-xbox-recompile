# Who writes the farm arena's bitmap address into its context object?
#
# Chain established this session:
#   [CARGS]  the ctor is HANDED base (+8) and bitmap (+10); it derives nothing.
#   [ASRC]   at the call site in sub_000DC160, the pushed base is `ecx + 0x800` where ecx is the
#            bitmap -- so the value that matters is the bitmap address, and ebx is just the size
#            (0x9FF800 = 10 MB - 0x800). Static readings of this wrapper mis-mapped the framing
#            twice, which is why both probes dump the guest stack instead.
#   Static:  recomp_0021.c:11291/11304 do `ecx = esi + 0x4B8; ecx = MEM32(ecx);` -- so the bitmap
#            is read from field +0x4B8 of the context object esi.
#
# For the farm construction [ASRC] #4, edx = esi + 0x4C8 = 0x0025E8B8, so esi = 0x0025E3F0 and the
# field is 0x0025E8A8. The value found there is 0x81DFA000, and the arena built from it
# (0x81DFA800..0x827FA000) starts BELOW A#3's end 0x81E98000 -- which is exactly where the page
# allocator was anchored. That overlap is the whole bug, so whoever stored 0x81DFA000 here is the
# party that chose the farm arena's location.
#
# Two outcomes matter. If the writer is a normal allocator call's return, the reservation is
# happening and is simply wrong (overlapping a live region) -- fix the reservation. If the field is
# filled from package data or a fixed table, the address is baked and our placement is what must
# change.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $f = (unsigned int *)(g_xbox_mem_offset + 0x0025E8A8u)
set $n = 0
printf "[F4B8] farm context field at host %p (guest 0x0025E8A8)\n", $f
printf "[F4B8] at-start: %08x\n", $f[0]

watch -l $f[0]
commands
  silent
  set $n = $n + 1
  printf "[F4B8] +0x4B8 <- %08x   (write %d)\n", $f[0], $n
  bt 6
  continue
end

continue
printf "\n[F4B8] run ended after %d writes\n", $n
