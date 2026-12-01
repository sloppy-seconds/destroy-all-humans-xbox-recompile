# Does the farm load if the title's heap is ~4 MB larger?
#
# The chain is fully measured (docs/arena-double-booking.md): the farm package group requests ~39 MB
# of sub-allocations, the title's heap is ~30 MB, so the farm arena's 10 MB reservation fails with
# ~3.7 MB to spare -- and sub_000DBA60 ignores the failure and builds the arena on live memory, which
# corrupts the record array and crashes.
#
# The heap size comes from one guest instruction in sub_000D8220:
#
#     esi = eax;            ; eax = total contiguous RAM the trial-allocation loop obtained
#     esi = esi - 0x1200000 ; the title's own 18 MB reservation for kernel/graphics
#
# Shrinking that immediate by 4 MB gives a ~34 MB heap, more than the 3.7 MB the farm is short.
# This is NOT a fix -- it is a falsification test of the whole diagnosis:
#
#   farm loads  -> capacity diagnosis confirmed end to end; the work becomes finding legitimate
#                  memory rather than guessing at causes;
#   still fails -> the 3.7 MB margin is not the blocker and several conclusions need re-examining.
#
# `sub esi, imm32` is 81 EE <imm32>, 0x1200000 little-endian = 00 00 20 01.
#
# NOTE on method: gdb's `find` command PRINTS a match but does not assign it to a convenience
# variable. A previous version of this script assumed it did, so $found kept its initial value and the
# patch landed at the start of the search range -- corrupting guest code at 0x10002 and killing the
# run before a single frame. Python is used here because it returns the address as a value.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

python
import gdb
base = int(gdb.parse_and_eval("g_xbox_mem_offset")) & 0xFFFFFFFFFFFFFFFF
lo = base + 0x10000
hi = base + 0x800000
pat = b"\x81\xee\x00\x00\x20\x01"
mem = bytes(gdb.selected_inferior().read_memory(lo, hi - lo))
hits = []
i = mem.find(pat)
while i != -1 and len(hits) < 8:
    hits.append(lo + i)
    i = mem.find(pat, i + 1)
print("[POKE] pattern hits: %d" % len(hits))
for h in hits:
    print("[POKE]   guest 0x%08X" % (h - base))
if hits:
    # Patch every hit: the same constant may be used more than once, and a partial patch would make
    # the experiment's meaning ambiguous.
    for h in hits:
        gdb.selected_inferior().write_memory(h + 2, b"\x00\x00\x0e\x00")  # -> 0x000E0000 = 14 MB
    h = hits[0]
    v = bytes(gdb.selected_inferior().read_memory(h, 6))
    print("[POKE] patched %d site(s) to sub esi,0x000E0000 (14 MB)" % len(hits))
    print("[POKE] verify first site: %s" % " ".join("%02x" % b for b in v))
else:
    print("[POKE] no match -- the compiler used a different encoding; aborting")
end

# Verify the experiment actually changed anything before interpreting the crash. The heap span is
# written by sub_000D8220 into the sub-allocator at MEM32(0x250A9C)+0x24: +0 start, +4 end.
# Baseline measured 0x81000000..0x82DE0000 = 30 MB; a successful patch should show ~34 MB.
set $heap = (unsigned int *)(g_xbox_mem_offset + 0x00278E58u)
set $k = 0
break sub_000DBAD0
commands
  silent
  set $k = $k + 1
  if $k <= 6
    printf "[SPAN] arena vtable call %d: heap start=%08x end=%08x  (%u MB)\n", $k, \
      $heap[9], $heap[10], ($heap[10] - $heap[9]) / 0x100000
  end
  continue
end

continue
printf "\n[POKE] run ended\n"
