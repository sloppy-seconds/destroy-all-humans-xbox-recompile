# obj+8 (guest 0x8207C808) holds 0x8207C7C4, a pointer into a data buffer, and the
# loop walks 32 dwords from it as resource pointers. Healthy element 0 has +8 = 0.
# Watch the field for that exact value to name whoever installed the bogus table.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $n = 0
printf "watching guest 0x8207C808 for value 0x8207C7C4\n"
watch *$p if *$p == 0x8207C7C4
commands
  silent
  set $n = $n + 1
  if $n <= 6
    printf "\n[TAB %d] 0x8207C808 = 0x8207C7C4\n", $n
    printf "  obj+0=%08x obj+4=%08x obj+C=%08x\n", *(unsigned int*)($p-8), *(unsigned int*)($p-4), *(unsigned int*)($p+4)
    bt 7
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
