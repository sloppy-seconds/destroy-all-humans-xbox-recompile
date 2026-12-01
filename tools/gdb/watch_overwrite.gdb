# Does the stream overwrite the record array at 0x8207C800?
#
# The bump allocator handed out a 176 KiB block (8207C800 -> 820A8800) but the stream
# descriptor claims size 0xB86000 (11 MiB), and the installer really did write at
# base+0xB85844. If the stream writes its full size into a 176 KiB block, it clobbers
# ~67 subsequent blocks -- including the record array at the block head.
#
# Predicts: record-shaped writes at 0x8207C800 FIRST, then bulk stream data over them.
# Watch UNCONDITIONALLY -- value-conditioned watches have misled this session repeatedly.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $p = (unsigned int *)(g_xbox_mem_offset + 0x8207C800u)
set $n = 0
printf "watching 0x8207C800 for ALL writes\n"
watch *$p
commands
  silent
  set $n = $n + 1
  if $n <= 25
    printf "\n[W %d] 0x8207C800 = %08X   pc=%s\n", $n, *$p, $pc
  end
  if $n == 25
    printf "\n... stopping at 25\n"
    detach
    kill
  end
  continue
end
continue
