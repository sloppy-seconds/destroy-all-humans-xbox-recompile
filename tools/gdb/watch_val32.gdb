# The value 32 that became the loop bound was already on the guest stack at
# esp+0x28 (0xF7F1D0, esp was 0xF7F1A8) when it was stored. Watch that slot to
# name the producer of the value, instead of trusting a backtrace line number.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $s = (unsigned int *)(g_xbox_mem_offset + 0x00F7F1D0u)
set $n = 0
printf "watching guest 0x00F7F1D0 (stack slot that held the bound)\n"
watch *$s if *$s == 32
commands
  silent
  set $n = $n + 1
  if $n <= 8
    printf "\n[V32 %d] 0xF7F1D0 = 32\n", $n
    bt 6
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
