# Sequence every write to the bad record's +8 field. The question is ordering: was a real
# table pointer installed first and then overwritten (by the lock's queue, or by texture
# data), or was it never a table at all? Earlier runs only ever caught the one write of
# 0x8207C7C4 because the watchpoint was conditioned on that value.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $n = 0
printf "watching guest 0x8207C808 (the field read as the resource table) -- ALL writes\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 12
    printf "\n[T8 %d] 0x8207C808 = %08x\n", $n, *$p
    bt 4
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
