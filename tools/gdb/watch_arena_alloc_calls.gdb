# Every arena-path allocation, with a deep backtrace -- address-independent.
#
# The previous attempt (watch_big_block.gdb) watched for the specific boundary value 0x81c1a000 that
# identified the 9.8 MB block in an earlier run. It never fired: the run produced no frames at all
# before its timeout, because a hardware watchpoint on the heap boundary stops gdb on every one of
# ~1400 heap operations, and a value match that depends on one run's layout is fragile anyway.
#
# Better to instrument the allocator entry point instead. sub_000DBA60 is the function that reserves
# arena memory (peek boundary -> round size -> sub_000D81B0 reserve), and it is called only a handful
# of times per run, so a plain breakpoint is cheap and does not depend on any address.
#
# What we are looking for: the earlier reconstruction found a ~9.8 MB live block (0x81242000..0x81c1a000,
# +0x9D8000) allocated through this path and still resident when the farm arena's own 10 MB reservation
# failed. Its size matches none of the five arena sizes the constructor reported, and the [AVT] probe
# saw only five calls to the vtable slot -- so a sixth caller of sub_000DBA60 exists that was never
# instrumented. Naming it is the point of this run.
#
# bt is taken at entry, before the function has done anything, so the frames are the caller's.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $n = 0
break sub_000DBA60
commands
  silent
  set $n = $n + 1
  printf "\n[ARENA] call %d to sub_000DBA60\n", $n
  bt 12
  printf "[ARENA] --- end ---\n"
  continue
end

continue
printf "\n[ARENA] total arena-path allocations: %d\n", $n
