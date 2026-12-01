# Control: how is a HEALTHY resource object constructed?
# 0x8176E000 showed bound=2 with its table at obj+1360 (a separate allocation).
# Find who builds it, so the broken object at 0x8207C800 can be compared against
# the normal construction instead of against a guess.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
set $h = (unsigned int *)(g_xbox_mem_offset + 0x8176E00Cu)
set $n = 0
printf "watching healthy obj->[0xC] at %p (guest 0x8176E00C)\n", $h
watch *$h
commands
  silent
  set $n = $n + 1
  if $n <= 6
    printf "\n[HLY %d] healthy obj->[0xC] = %u, obj->[8] = %x\n", $n, *$h, *(unsigned int*)((char*)g_xbox_mem_offset + 0x8176E008u)
    bt 6
  end
  continue
end
continue
printf "\ntotal writes to healthy obj->[0xC]: %d\n", $n
