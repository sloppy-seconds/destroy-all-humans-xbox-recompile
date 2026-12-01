# The bad block's stream descriptor is the consumer (0x811F1100) and its 16-bit status at
# +0x10 reads 0xFF58 (-168). Healthy streams are small positive. Watch the halfword and find
# the write that drives it negative -- a counter underflow would show as more decrements than
# increments.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (short *)(g_xbox_mem_offset + 0x811F1110u)
set $n = 0
printf "watching 16-bit stream status at guest 0x811F1110\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 14
    printf "\n[ST %d] status = %d (0x%04x)\n", $n, *$p, (unsigned short)*$p
    bt 4
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
