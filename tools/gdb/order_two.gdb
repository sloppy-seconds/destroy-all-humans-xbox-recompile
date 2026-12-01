# One run, both writers, so the order is unambiguous:
#   0x8207C808  <- sub_000DA4D0 list insert (next pointer)
#   0x811F1114  <- bump allocator writing the consumer's arena cursor = 0x8207C800
# If the allocator write comes first, the allocator handed out memory the list then
# overwrote. If the list write comes first, the consumer took memory already in use.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $tab = (unsigned int *)(g_xbox_mem_offset + 0x8207C808u)
set $cur = (unsigned int *)(g_xbox_mem_offset + 0x811F1114u)
set $n = 0
printf "watching list-insert site and arena cursor together\n"
watch *$tab if *$tab == 0x8207C7C4
commands
  silent
  set $n = $n + 1
  printf "\n[ORDER %d] LIST INSERT wrote 0x8207C808 = 0x8207C7C4\n", $n
  bt 3
  continue
end
watch *$cur if *$cur == 0x8207C800
commands
  silent
  set $n = $n + 1
  printf "\n[ORDER %d] ALLOCATOR wrote cursor 0x811F1114 = 0x8207C800\n", $n
  bt 3
  continue
end
continue
printf "\ntotal events: %d\n", $n
