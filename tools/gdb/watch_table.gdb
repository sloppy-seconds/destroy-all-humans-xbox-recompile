# obj->[8] = obj-60 and obj->[0xC] = 32 are mutually exclusive: a 32-entry table
# at obj-60 would overlap obj itself. Find who installed the table pointer, and
# whether a healthy count (10) or the anomalous one (32) was paired with it.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $tbl = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $bnd = (unsigned int *)(g_xbox_mem_offset + 0x8207C80Cu)
set $n = 0
printf "watching table ptr at %p (guest 0x8207C808)\n", $tbl
watch *$tbl if *$tbl == 0x8207C7C4u
commands
  silent
  set $n = $n + 1
  printf "\n[TBL %d] obj->[8] = obj-60, obj->[0xC] = %u\n", $n, *$bnd
  bt 6
  printf "table contents (0x8207C7C4, 16 dwords):\n"
  x/16wx (char *)g_xbox_mem_offset + 0x8207C7C4u
  continue
end
continue
printf "\ntotal writes of obj-60 to the table pointer: %d\n", $n
