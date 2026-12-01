# The bad record's lock took its contended path, so someone already holds it. The lock
# state is at obj+0 / obj+4 (tagged pointer). Watch obj+4 for every write: the first one
# should be the acquisition that succeeded and never released.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C804u)
set $n = 0
printf "watching lock state word guest 0x8207C804\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 8
    printf "\n[LK %d] 0x8207C804 = %08x   (obj+0=%08x obj+8=%08x obj+C=%08x)\n", $n, *$p, \
      *(unsigned int*)($p-4), *(unsigned int*)($p+4), *(unsigned int*)($p+8)
    bt 5
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
