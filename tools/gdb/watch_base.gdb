# The resource loop's array base is read from frame+0x24, and at the bad instance
# frame = 0x8208B590 (a heap context block, not a stack frame), so the slot that
# holds the bogus base 0x8207C800 is guest 0x8208B5B4. Watch it to name whoever
# stored that pointer.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8208B5B4u)
set $n = 0
printf "watching guest 0x8208B5B4 (loop frame+0x24) for value 0x8207C800\n"
watch *$p if *$p == 0x8207C800
commands
  silent
  set $n = $n + 1
  if $n <= 6
    printf "\n[BASE %d] 0x8208B5B4 = 0x8207C800\n", $n
    printf "  frame+0x20=%08x frame+0x24=%08x frame+0x28=%08x\n", \
      *(unsigned int*)($p-4), *(unsigned int*)$p, *(unsigned int*)($p+4)
    bt 8
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
