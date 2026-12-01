# entry[0]'s arena-offset field at guest 0x828A08B0 reads 0, but entries 1..7 form
# a strict +0x180 progression that extrapolates to 0x400 for entry 0. So either
# nobody ever writes it, or something writes 0x400 and it is overwritten.
# This distinguishes the two.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $e = (unsigned int *)(g_xbox_mem_offset + 0x828A08B0u)
set $n = 0
printf "watching entry[0].offset at %p (guest 0x828A08B0)\n", $e
watch *$e
commands
  silent
  set $n = $n + 1
  if $n <= 10
    printf "\n[E0 %d] entry[0].offset = %x\n", $n, *$e
    bt 6
  end
  continue
end
continue
printf "\ntotal writes to entry[0].offset: %d\n", $n
