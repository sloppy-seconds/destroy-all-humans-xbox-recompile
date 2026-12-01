# Ordering test, one run: the [DISP] probe (compiled in) logs what the dispatcher READ from
# consumer+0x10, and this watchpoint logs every WRITE to it. If the dispatcher reads before
# the write that makes the value valid, that is the missing ordering guarantee.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (short *)(g_xbox_mem_offset + 0x811F1110u)
set $n = 0
printf "=== interleaving writes to consumer+0x10 with dispatcher reads ===\n"
watch *$p
commands
  silent
  set $n = $n + 1
  printf "[W  %d] consumer+0x10 = %d (0x%04x)\n", $n, *$p, (unsigned short)*$p
  continue
end
continue
printf "\ntotal writes observed: %d\n", $n
