# The resource loop iterates obj->[0xC] == 32 slots over a table at obj->[8] that
# is only 15 slots (60 bytes below obj). Healthy instances measured bound in
# {0,2,7}. Catch who writes the bound, and who writes the table pointer, for the
# object at 0x8207C800.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $bnd = (unsigned int *)(g_xbox_mem_offset + 0x8207C80Cu)
set $tbl = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $n = 0
printf "watching bound at %p (guest 0x8207C80C) and table at %p (guest 0x8207C808)\n", $bnd, $tbl
watch *$bnd if *$bnd == 0x20
commands
  silent
  set $n = $n + 1
  printf "\n[BND %d] obj->[0xC] = 32, obj->[8] = %x\n", $n, *$tbl
  bt 8
  printf "guest esp=%x ebp=%x\n", g_esp, g_ebp
  printf "guest esp+0x00..0x2c:\n"
  x/12wx (char *)g_xbox_mem_offset + (unsigned int)g_esp
  printf "guest ebp+0x00..0x1c:\n"
  x/8wx (char *)g_xbox_mem_offset + (unsigned int)g_ebp
  printf "obj 0x8207C800 -0x10..+0x20:\n"
  x/13wx (char *)g_xbox_mem_offset + 0x8207C7F0u
  continue
end
continue
printf "\ntotal writes of 32 to the bound: %d\n", $n
