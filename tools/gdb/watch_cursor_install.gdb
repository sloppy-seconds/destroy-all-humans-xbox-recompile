# Who installs the bump allocator's arena base?
#
# The bump cursor at 0x811F1114 is written 12 times; the 12th value is 0x8207C800, which is the
# block the record array lives in. The title's heap then hands out 0x8207C820 and 34 more blocks
# INSIDE that block -- the heap's first block is exactly bump_start + 0x20, which looks like the
# heap was already sitting there when the arena base was installed.
#
# Question: who writes 0x8207C800 into the cursor, and where does the value come from?
# Print $pc with x/i (gdb printf %s dereferences -- that produced garbage earlier).
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x811F1114u)
set $n = 0
printf "watching bump cursor 0x811F1114 for the write of 0x8207C800\n"
watch *$p if *$p == 0x8207C800u
commands
  silent
  set $n = $n + 1
  printf "\n[CURSOR %d] 0x811F1114 = 0x8207C800\n", $n
  x/i $pc
  bt 10
  if $n >= 2
    detach
    kill
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
