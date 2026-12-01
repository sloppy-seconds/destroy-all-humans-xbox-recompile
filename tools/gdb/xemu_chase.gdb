# Does hardware's record +0xC hold a pointer where ours holds an offset?
#
# docs 4q: our chase at guest 0x000DEBE9 produces the faulting value exactly --
#
#   rec=816F6FCC  a=*(rec+0xC)=00013B30  b=*(a+0xC)=2B02E0C1  base=826A2800  sum=AD6D08C1 -> fault
#
# and every `a` we ever see is a small evenly spaced number (0x580, 0x700, 0x880, 0xA00 ...), i.e. an
# unresolved OFFSET, not a pointer. If hardware's `a` is a pointer, the divergence is a fixup pass that
# converts stored offsets into addresses which our run skips or runs too late -- a specific routine.
# If hardware's `a` is also an offset, then 4q is wrong and the dereference is not what hardware does
# here at all, which would point at the translation of this block instead.
#
# Both outcomes are decisive, which is why this is worth a drive.
set confirm off
set pagination off
target remote localhost:1234

set $n = 0
break *0x000DEBE9
commands
  silent
  set $n = $n + 1
  set $rec = $eax
  set $a = *(unsigned int *)($rec + 0xC)
  set $base = *(unsigned int *)($esi + 0x14)
  if $n <= 300
    if $a >= 0x80000000 && $a < 0x84000000
      printf "[CHASE] %3d rec=%08x a=%08x PTR     base=%08x sum=%08x\n", $n, $rec, $a, $base, \
        (*(unsigned int *)($a + 0xC) + $base)
    else
      printf "[CHASE] %3d rec=%08x a=%08x OFFSET  base=%08x\n", $n, $rec, $a, $base
    end
  end
  continue
end

continue
