# What does hardware hold in the stack slot that is garbage in our run?
#
# Our crash, from an unperturbed core dump (docs section 4f), faults at guest 0x000CE7C3:
#
#     eax = MEM32(esp + 0x14);
#     edx = MEM32(ecx + eax * 4 + 0x3404);
#     MEM32(ecx + eax * 4 + 0x3404) = ebx;      <-- SIGSEGV
#
# with eax = 0x8B000000. The function validates eax against 0x100 and 0xFFFFFFFF first, and 0x8B000000
# passes both, so this is not a missed bounds check -- the value itself is wrong. It is a slot index
# read out of a record the title expected to be sane.
#
# So the question narrows to: on hardware, what is in [esp+0x14] when this instruction runs? If it is a
# small index, we can compare the surrounding record and find what we fill differently. If hardware also
# sees large values here, then this instruction is simply never reached on a healthy run and the real
# divergence is upstream.
#
# Breakpoint is on the faulting instruction itself, which sits inside a loop, so output is capped.
set confirm off
set pagination off
target remote localhost:1234

set $n = 0
break *0x000CE7C3
commands
  silent
  set $n = $n + 1
  if $n <= 40
    set $idx = *(unsigned int *)($esp + 0x14)
    printf "[SLOT] %2d [esp+0x14]=%08x idx=%u ecx=%08x ebx=%08x target=%08x\n", \
      $n, $idx, $idx, $ecx, $ebx, ($ecx + $idx*4 + 0x3404)
  end
  continue
end

# Also record how the function was entered, so a bad value can be attributed to a caller.
set $m = 0
break *0x000CE770
commands
  silent
  set $m = $m + 1
  if $m <= 40
    printf "[ENTER] %2d ret=%08x [esp+0x14]=%08x\n", $m, *(unsigned int *)$esp, \
      *(unsigned int *)($esp + 0x14)
  end
  continue
end

continue
