# Which code sizes this table? Watch the dword that holds the assumed size (0x38) and catch
# the write. Frame #0 attribution has been wrong before in this lifted code, so print $pc and
# symbolise it with addr2line afterwards rather than trusting the frame name.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C7C8u)
set $n = 0
printf "watching 0x8207C7C8 (assumed table size field) for the write of 0x38\n"
watch *$p if *$p == 0x38
commands
  silent
  set $n = $n + 1
  if $n <= 3
    printf "\n[TABLESIZE %d] 0x8207C7C8 = 0x38   pc=%s\n", $n, $pc
    bt 8
  end
  continue
end
continue
printf "\ntotal: %d\n", $n
