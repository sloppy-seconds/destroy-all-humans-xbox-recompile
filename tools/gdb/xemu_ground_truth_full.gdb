# Full ground-truth capture from xemu, to diff against the recompiler.
#
# The first probe (xemu_ground_truth.gdb) returned eax = 0x03CE8001 = 60 MB, i.e. a 42 MB heap, where
# the recompiler measures ~48 MB obtainable and a 30 MB heap. So a real kernel leaves the title ~12 MB
# MORE free memory at boot than our loader does -- which revives the capacity hypothesis the generated-
# code experiment appeared to kill. That experiment only shrank the title's subtraction constant; it left
# the heap BASE at 0x81000000. On a real kernel the heap is a contiguous allocation and lands wherever
# the kernel puts it, so base geometry may differ as much as size. This script measures both.
#
# Addresses are shared with the recompiler because the translator preserved guest addresses:
#   0x000D8245  `sub esi, 0x1200000` in sub_000D8220; eax = what the trial loop obtained
#   0x000DBA60  sub-allocator entry; ecx = requested size (47 calls/run in the recompiler)
#   0x000DBAD0  arena vtable slot 0 -- the five arena constructions
#   0x00278E58  the general heap object; +0x24 = low boundary, +0x28 = high boundary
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

# Heap span as the arena path sees it.
set $k = 0
break *0x000DBAD0
commands
  silent
  set $k = $k + 1
  if $k <= 8
    printf "[GT] arena call %d: heap %08x..%08x (%u MB) req=%u KB\n", $k, \
      $heap[9], $heap[10], ($heap[10]-$heap[9])/0x100000, $ecx/1024
  end
  continue
end

# Every sub-allocation, so the farm group's demand can be summed on hardware and compared with the
# ~39 MB the recompiler requests.
set $n = 0
break *0x000DBA60
commands
  silent
  set $n = $n + 1
  if $n <= 60
    printf "[GT] alloc %d req=%u KB free=%u KB\n", $n, $ecx/1024, ($heap[10]-$heap[9])/1024
  end
  continue
end

continue
