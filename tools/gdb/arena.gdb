# Is the arena at 0x8207C800 ever filled with level data, or is it allocated and
# left empty? Watch the first dwords of the arena and show who writes them.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $a = (unsigned int *)(g_xbox_mem_offset + 0x8207C800u)
set $n = 0
printf "watching arena dword at host %p (guest 0x8207C800)\n", $a
watch *$a
commands
  silent
  set $n = $n + 1
  if $n <= 12
    printf "\n[AENA %d] arena[0] = %x\n", $n, *$a
    bt 4
  end
  continue
end
continue
printf "\ntotal writes to arena[0]: %d\n", $n
