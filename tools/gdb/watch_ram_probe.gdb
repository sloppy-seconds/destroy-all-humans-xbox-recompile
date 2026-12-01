# What host function backs the import slot the title probes RAM through?
#
# Chain (docs/arena-double-booking.md):
#   sub_000D8220 builds the heap span as [p, p + (total - 0x1200000)] and stores it into the two
#   boundary fields the arena allocator later peeks without reserving.
#   `total` comes from sub_000D80B0, which is a PROBE LOOP: it doubles a size and repeatedly calls
#   sub_000B4383 until the call fails -- i.e. the title discovers its available RAM by trial
#   contiguous allocation, not by a statistics query.
#   sub_000B4383 dispatches through MEM32(0x225B00), an import-table slot the loader fills with a
#   host thunk.
#
# So the heap span -- and therefore where every arena lands -- is decided by how our emulation
# answers these trial allocations. If we answer with something derived from host memory rather than
# the Xbox's 64 MB, the title derives a span that does not match what it would have on hardware, and
# the peeks land in live territory. That would make this an emulation-side layout bug with a clean
# fix, which is the outcome we were hoping for.
#
# This script names the thunk and then traces the trial loop: every probe size and whether it
# succeeded, so we can see exactly what total the title settled on and compare it against 64 MB.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $iat = (unsigned int *)(g_xbox_mem_offset + 0x00225B00u)
printf "[IAT] MEM32(0x225B00) = %08x\n", $iat[0]
printf "[IAT] as host ptr = %p\n", (void*)(uintptr_t)$iat[0]
printf "[IAT] symbol: "
info symbol (uintptr_t)$iat[0]

# Trial loop: sub_000B4383 is called once per probe with the requested size in the first arg slot.
set $n = 0
break sub_000B4383
commands
  silent
  set $n = $n + 1
  if $n <= 60
    # cdecl: esp+0 return, esp+4 size, esp+8, esp+0xC, esp+0x10
    printf "[PROBE] %2d size=%08x (%6d) a1=%08x a2=%08x a3=%08x\n", $n, \
      *(unsigned int*)((char*)$esp + 4), *(unsigned int*)((char*)$esp + 4), \
      *(unsigned int*)((char*)$esp + 8), *(unsigned int*)((char*)$esp + 0xC), \
      *(unsigned int*)((char*)$esp + 0x10)
  end
  continue
end

# The resulting span, once sub_000D8220 has written it.
set $heap = (unsigned int *)(g_xbox_mem_offset + 0x00278E58u)
break sub_000D8220
commands
  silent
  printf "[SPAN] sub_000D8220 entered; heap currently +24=%08x +28=%08x +2C=%08x +30=%08x\n", \
    $heap[9], $heap[10], $heap[11], $heap[12]
  continue
end

continue
printf "\n[IAT] total trial-allocation calls: %d\n", $n
printf "[IAT] final heap span: +24=%08x +28=%08x +2C=%08x +30=%08x\n", \
  $heap[9], $heap[10], $heap[11], $heap[12]
