# Full C-level call stacks for every arena construction (sub_0019F250).
#
# Purpose: A (obj 0025E7EC, 10 MB) is constructed TWICE — at 0x81498800 and later at 0x81DFA800 —
# with arena B (0025F3F0, 3 MB) built in between. The guest stack dumps taken earlier showed the
# same top frames for all five constructions (return 000DDE55 inside sub_000DDE30), so the
# difference must be further up. gdb's backtrace walks the C stack of the lifted code, which is the
# only place that difference shows.
#
# Hit order is known from the [CTOR] logs, so the stack alone identifies each construction:
#   1  obj 0025CFE4   1 MB
#   2  obj 0025DBE8   1 MB
#   3  obj 0025E7EC  10 MB   A, first construction  (0x81498800)
#   4  obj 0025F3F0   3 MB   B
#   5  obj 0025E7EC  10 MB   A, SECOND construction (0x81DFA800)  <-- the one that swallows B
#
# Recipe notes (HANDOFF.md §6):
#   - disable-randomization BEFORE run, or g_xbox_mem_offset moves and guest addresses are wrong
#   - SIGSEGV must be passed through: it is this project's MMIO interception mechanism
#   - guest registers are C locals, not gdb-visible; at function entry they are not yet loaded,
#     so the arguments are not read here — the stack is, and that is what this run is for
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
set pagination off
set $hits = 0

break main.c:707
run
next

break sub_0019F250
commands
  silent
  set $hits = $hits + 1
  printf "\n=== CTOR hit %d of 5 (expect 3 = A#3, 4 = B, 5 = A#5) ===\n", $hits
  bt 22
  if $hits >= 5
    printf "\n[all five constructions seen]\n"
    quit
  end
  continue
end

continue
