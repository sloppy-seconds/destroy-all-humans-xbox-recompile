# Ground truth: what does a real Xbox kernel give the title's trial-allocation loop?
#
# Our recompiler measures ~44 MB obtainable, a ~30 MB heap, and the farm arena failing for want of
# ~3.7 MB. Whether that is faithful or our loader eating too much can only be answered by a real
# kernel. xemu runs the retail disc on a Complex 4627 dev BIOS, so the title's own allocator code
# runs unmodified against a genuine XDK kernel.
#
# Guest addresses are the same ones the recompiled C is named after, because the XBE loads flat and
# the translator preserved addresses: sub_000D8220 -> 0x000D8220.
#
#   0x000D8245  the `sub esi, 0x1200000` inside sub_000D8220; eax at that moment is exactly what the
#               trial loop obtained, so eax is the number we came for.
#   0x000DBA60  the sub-allocator entry; ecx = requested size. Counting hits and sizes here tells us
#               whether the farm really asks for ~39 MB on hardware too, or whether our demand is
#               inflated.
#
# QEMU's stub uses guest virtual addresses; the Xbox runs code flat with no paging, so these are the
# literal addresses.
set confirm off
set pagination off

target remote localhost:1234

# The stub stops at reset with -S. Break before the heap is sized, then let it run to that point.
break *0x000D8245
commands
  silent
  printf "[GT] trial loop obtained eax = 0x%08X (%u MB)  -> heap = eax - 0x1200000 = %u MB\n", \
    $eax, $eax/0x100000, ($eax - 0x1200000)/0x100000
  continue
end

continue
