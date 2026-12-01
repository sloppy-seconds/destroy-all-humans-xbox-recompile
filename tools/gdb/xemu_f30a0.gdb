# Does hardware ever take the farm path through sub_000F30A0?
#
# Our run faults because sub_000CE770 is handed MEM32(obj-24) as a pointer and that field is garbage
# (docs 4g). Three objects showed the same shape:
#
#   obj=82F6E85C  field(-24)=E6405A53   (-20)=82F6E8E0  (-16)=0  (-12)=7
#
# The sharpest clue was that the farm caller 0x000F30B4 -- a return address INSIDE sub_000F30A0 -- never
# appeared among hardware's callers of sub_000CE770 (which were 0x000F7282, 0x000F2FB2, 0x000F0891).
# Two very different meanings, and this distinguishes them:
#
#   hardware never calls sub_000F30A0 on this path -> we are taking a path hardware does not, and the
#       question becomes what leads us there (a branch condition, a flag, a failed call earlier);
#   hardware does call it, with a sane obj-24 -> the field itself is the difference, and we diff the
#       object against hardware's and find who wrote it.
#
# Logs the object, the field, and who called sub_000F30A0. Field is flagged when it is not a pointer
# into the 64 MB window, matching dah_f30a0_probe's rule so the two sides are comparable.
set confirm off
set pagination off
target remote localhost:1234

set $n = 0
break *0x000F30A0
commands
  silent
  set $n = $n + 1
  set $obj = $ecx
  set $f = *(unsigned int *)($ecx - 24)
  set $bad = ($f < 0x80000000 || $f > 0x84000000)
  if $n <= 200
    printf "[F30A0] %3d obj=%08x f(-24)=%08x %s caller=%08x (-20)=%08x (-16)=%08x (-12)=%08x\n", \
      $n, $obj, $f, $bad ? "<< BAD" : "     ", *(unsigned int *)$esp, \
      *(unsigned int *)($ecx - 20), *(unsigned int *)($ecx - 16), *(unsigned int *)($ecx - 12)
  end
  continue
end

continue
