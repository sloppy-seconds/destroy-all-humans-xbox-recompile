# Refined: the bad record's table pointer is obj-60 (0x8207C7C4) while healthy records get
# obj+0x550 (8176E000 -> 8176E550). A 32-entry table needs 128 bytes; only 60 exist below the
# object, which is what makes index 17 alias obj+8. Catch the write that installs the negative
# pointer and name its caller.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $n = 0
printf "watching obj+8 for the write that installs 0x8207C7C4 as the table pointer\n"
watch *$p if *$p == 0x8207C7C4
commands
  silent
  set $n = $n + 1
  if $n <= 3
    printf "\n[TABLEPTR %d] obj+8 = 0x8207C7C4 (obj = 0x8207C800, so table = obj - 60)\n", $n
    bt 12
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
