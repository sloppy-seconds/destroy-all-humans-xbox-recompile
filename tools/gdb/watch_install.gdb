# The one solid difference in the whole investigation: a healthy record's +8 gets a real
# table pointer installed, the bad record's never does. Watch the healthy field and take a
# DEEP backtrace to see the full initialization chain -- then we can ask whether that chain
# ever ran for the block at 0x8207C800.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8176E008u)
set $n = 0
printf "watching healthy record +8 for the table-install write, deep backtrace\n"
watch *$p if *$p == 0x8176E550
commands
  silent
  set $n = $n + 1
  if $n <= 2
    printf "\n[INSTALL %d] 0x8176E008 = 0x8176E550\n", $n
    bt 14
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
