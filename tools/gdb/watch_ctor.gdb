# Who creates/initializes the consumer object at guest 0x811F1100?
# Its first field is the code pointer 0x000932A1 (measured twice, stable).
# If this watchpoint never fires, nobody ever wrote it -> the object is stale
# memory that was never constructed, which is the reframe we are testing.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $c = (unsigned int *)(g_xbox_mem_offset + 0x811F1100u)
printf "watching host %p (guest 0x811F1100) for 0x000932A1\n", $c
watch *$c if *$c == 0x000932A1
continue
printf "\n=== CONSUMER CLASS POINTER WRITTEN ===\n"
printf "value = %x\n", *$c
bt 12
printf "\n--- object after construction (guest 0x811F1100 +0x00..0x28) ---\n"
x/11wx $c
