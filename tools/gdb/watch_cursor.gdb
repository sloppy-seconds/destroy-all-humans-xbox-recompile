# Full write history of the consumer's arena cursor (guest 0x811F1114).
# The bump allocator's steps should be comparable to the entry-table offsets
# (0x580, 0x700, 0x880, ...). Polling from C was too coarse and caught recycled
# memory; this is the real watchpoint, unconditional, with a hit cap.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $w = (unsigned int *)(g_xbox_mem_offset + 0x811F1114u)
set $n = 0
set $prev = 0
printf "watching arena cursor at %p (guest 0x811F1114)\n", $w
watch *$w
commands
  silent
  set $n = $n + 1
  if $n <= 16
    printf "\n[CUR %d] %x -> %x (delta %d)\n", $n, $prev, *$w, (int)(*$w - $prev)
    set $prev = *$w
    bt 3
  end
  continue
end
continue
printf "\ntotal writes to the cursor: %d\n", $n
