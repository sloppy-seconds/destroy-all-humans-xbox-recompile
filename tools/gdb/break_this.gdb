# DEAD END, kept so it is not retried.
#
# Goal: find who calls sub_000D97F0 with this = 0x8207C800 (the address that is both a
# lock-free list head and the consumer's resource record array).
#
# Why it does not work: the recompiler keeps guest registers in C locals, not in host
# registers, so `if $ecx == ...` tests the host register and never matches, and `if ecx
# == ...` fails with "No symbol ecx in current context" -- the local is not addressable
# from gdb in this build (optimized out or not tracked at any line gdb will accept).
#
# What does work for the same question: watchpoints on the memory the callee writes, with
# a value condition (see watch_tableptr.gdb, watch_base.gdb). Those named the writer and
# gave a backtrace. Prefer deriving an address+value from a probe and watching that.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
printf "this script cannot work; see the header comment\n"
