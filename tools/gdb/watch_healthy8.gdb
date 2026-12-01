# Healthy record 0x8176E000 has +8 = 0x8176E550 (a real table) and +C = 2, and it
# survives. If the lock (sub_000D97F0) never writes +8 on the uncontended path, then
# the bad record's +8 being overwritten means the contended path was taken -- and the
# loop is reading its table/count from the bytes the lock uses when it blocks.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8176E008u)
set $n = 0
printf "watching healthy record +8 (guest 0x8176E008)\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 6
    printf "\n[H8 %d] 0x8176E008 = %08x\n", $n, *$p
    bt 4
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
