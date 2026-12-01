# Ordering test: does the block get recycled BEFORE the loader takes the pointer,
# or AFTER (a true use-after-free)? Watch both addresses in one run and print the
# interleaved sequence.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $seq = 0
set $slot  = (unsigned int *)(g_xbox_mem_offset + 0x00F7FCBCu)
set $blk   = (unsigned int *)(g_xbox_mem_offset + 0x811F1100u)
watch *$slot if *$slot == 0x811F1100u
commands
  silent
  set $seq = $seq + 1
  printf "\n[SEQ %d] STACK SLOT <- 0x811F1100 (pointer taken)\n", $seq
  bt 3
  continue
end
watch *$blk
commands
  silent
  set $seq = $seq + 1
  printf "[SEQ %d] BLOCK 0x811F1100 written, value now %x\n", $seq, *$blk
  continue
end
continue
printf "\ndone\n"
