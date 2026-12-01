# The stale pointer to the recycled block 0x811F1100 lives on the guest stack at
# 0x00F7FCBC (= esp+0x3C of the loader frame). Catch who stores it there.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $s = (unsigned int *)(g_xbox_mem_offset + 0x00F7FCBCu)
set $n = 0
printf "watching host %p (guest stack 0x00F7FCBC)\n", $s
watch *$s if *$s == 0x811F1100u
commands
  silent
  set $n = $n + 1
  printf "\n--- stack slot written with 0x811F1100 (hit %d) ---\n", $n
  bt 8
  continue
end
continue
printf "\ntotal: %d\n", $n
