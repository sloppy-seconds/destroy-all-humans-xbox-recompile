# Hardware's FULL table walk through the farm, with the branch outcome per index.
#
# The earlier slot capture (xemu_slot.gdb) had `if $n <= 40`, so hardware's walk appeared to stop at
# idx=25 -- that was the probe's limit, not the title's. Our run faults at idx=0x2E (46), and the
# comparison that matters is whether hardware also reaches 46 and what it finds there.
#
# The guard that decides whether the faulting dereference happens at all:
#
#     edx = MEM32(ecx + eax*4 + 0x3404);      ; table[idx]
#     if (edx != 0) goto loc_000CE826;        ; FILLED -> skip, ebx never dereferenced
#   loc_000CE7C3:
#     MEM32(ecx + eax*4 + 0x3404) = ebx;
#     ecx = MEM32(ebx);                       ; <-- our fault, only reachable when table[idx]==0
#
# So break on BOTH arms. EMPTY means the path that can fault; FILLED means the safe skip. If hardware
# reaches 46 and takes FILLED while ours takes EMPTY, the difference is table population, and the next
# question is who fills slot 46 on hardware.
set confirm off
set pagination off
target remote localhost:1234

set $e = 0
break *0x000CE7C3
commands
  silent
  set $e = $e + 1
  if $e <= 4000
    printf "[WALK] %4d EMPTY idx=%u ecx=%08x ebx=%08x caller=%08x\n", $e, $eax, $ecx, $ebx, \
      *(unsigned int *)($esp + 0x10)
  end
  continue
end

set $f = 0
break *0x000CE826
commands
  silent
  set $f = $f + 1
  if $f <= 4000
    printf "[WALK] %4d FILLED idx=%u ecx=%08x caller=%08x\n", $f, $eax, $ecx, \
      *(unsigned int *)($esp + 0x10)
  end
  continue
end

continue
