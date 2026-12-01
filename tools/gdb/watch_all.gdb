# Does ANYTHING write the consumer object at guest 0x811F1100?
# The conditional watchpoint on its supposed class pointer never fired, so either
# the object is never constructed, or field 0 is not a class pointer.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $c = (unsigned int *)(g_xbox_mem_offset + 0x811F1100u)
set $n = 0
printf "watching host %p (guest 0x811F1100), all writes\n", $c
watch *$c
commands
  silent
  set $n = $n + 1
  if $n <= 10
    printf "\n--- write %d to c+0: value=%x ---\n", $n, *$c
    bt 4
  end
  continue
end
continue
printf "\ntotal writes to guest 0x811F1100 observed: %d\n", $n
