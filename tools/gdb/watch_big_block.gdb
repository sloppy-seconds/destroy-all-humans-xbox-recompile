# Who allocates the 9.8 MB block that is still live when the farm arena fails to reserve?
#
# Reconstructed from the boundary log (docs/arena-double-booking.md): at the moment low and high
# converge at 0x81DFA000 -- the instant the farm arena's 10 MB reservation fails -- the heap holds
# 27.6 MB of live blocks in a ~30 MB span. The largest is a single jump:
#
#   LOW 0x81242000 -> 0x81c1a000   (+0x9D8000, ~9.8 MB)
#     #2 sub_000DBA60:9748   the arena allocation path
#     #3 sub_000DBAD0:9796   the arena vtable slot
#
# Two things make this worth chasing. First, it is arena-path memory still resident exactly when the
# farm needs its own 10 MB. Second, its size matches none of the five arena sizes the constructor
# reported (0x100000 x2, 0x300000, 0xA00000 x2) -- and the [AVT] probe showed only five calls to that
# vtable site. So this is a SIXTH arena-path allocation arriving through a different caller of
# sub_000DBA60, which the earlier probes never instrumented.
#
# bt 4 stopped at the vtable and could not name the owner. This run takes a full backtrace at the
# moment of that allocation, plus the same for the two smaller neighbours, so the owning subsystem is
# identifiable rather than inferred.
#
# If this block belongs to a phase that should already have been torn down, the heap exhaustion -- and
# therefore the whole crash -- is a leak rather than a capacity limit, which is a far narrower fix.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $low = (unsigned int *)(g_xbox_mem_offset + 0x00278E84u)
set $seen = 0

watch -l $low[0]
commands
  silent
  if $low[0] == 0x81c1a000u
    printf "\n[BIG] LOW -> 0x81c1a000 : the 9.8 MB arena-path allocation\n"
    bt 14
    printf "[BIG] --- end backtrace ---\n"
  end
  if $low[0] == 0x81d7a000u
    printf "\n[NBR] LOW -> 0x81d7a000 : the 1.4 MB neighbour\n"
    bt 10
  end
  continue
end

continue
printf "\n[BIG] final LOW = %08x\n", $low[0]
