# Print the title's heap span at each arena allocation (no patching -- see poke_heap_reserve.gdb).
#
# Used to verify the generated-code experiment that changes sub_000D8220's `esi - 0x1200000`
# (the title's own 18 MB kernel/graphics reservation). Baseline span is 0x81000000..0x82DE0000,
# ~30 MB. If the experiment is valid the span must grow by the amount the constant shrank; if it does
# not, the experiment tested nothing and the resulting crash says nothing about the diagnosis.
#
# That distinction matters here: an earlier attempt poked the guest BYTES and appeared to change
# nothing -- because in a static recompiler the guest bytes are never executed, only the translated
# C is. A silent no-op experiment is worse than none, since it reads as a negative result.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $heap = (unsigned int *)(g_xbox_mem_offset + 0x00278E58u)
set $k = 0
break sub_000DBAD0
commands
  silent
  set $k = $k + 1
  if $k <= 6
    printf "[SPAN] arena call %d: heap %08x..%08x  (%u MB)\n", $k, $heap[9], $heap[10], \
      ($heap[10] - $heap[9]) / 0x100000
  end
  continue
end

continue
printf "\n[SPAN] run ended\n"
