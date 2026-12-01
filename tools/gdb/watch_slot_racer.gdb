# The store at loc_000F0A38 writes 0x820D9570 to slot 0x8207C808 and the immediate re-read
# returns 0xFF666742. Same thread, straight-line code, no intervening write by that thread.
# So something else writes this slot. Watch it unconditionally and let gdb name the thread.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $n = 0
printf "watching resource slot 0x8207C808 for ALL writers\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 40
    printf "[SLOT %d] 0x8207C808 = %08x  (gthread %d)\n", $n, *$p, (int)$_gthread
  end
  continue
end
continue
printf "\ntotal writes to the slot: %d\n", $n
