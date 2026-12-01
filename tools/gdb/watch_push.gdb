# The only holders of 0x8207C800 are guest stack slots (F7FC84, F7FC94, F7FCC4,
# F7FCF4, F7FCFC). Watch the first of them for the value to name the call that
# first put the consumer's arena base on the stack as if it were a node pointer.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x00F7FC84u)
set $n = 0
printf "watching guest 0x00F7FC84 for value 0x8207C800\n"
watch *$p if *$p == 0x8207C800
commands
  silent
  set $n = $n + 1
  if $n <= 4
    printf "\n[PUSH %d] 0xF7FC84 = 0x8207C800\n", $n
    bt 8
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
