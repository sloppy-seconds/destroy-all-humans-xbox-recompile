# Who writes the base field of the 3 MB bitmap arena (guest object 0x0025F3F0)?
#
# Established before this script (runs 10-11 in /var/tmp/ng10, ng11):
#   arena A  obj=0025E7EC  base=81DFA800  5120 granules x 0x800 = 10 MB   bitmap @81DFA000
#   arena B  obj=0025F3F0  base=81EF0800  1536 granules x 0x800 =  3 MB   bitmap @81EF0000
#   B lies entirely inside A. The record block 0x8207C800 is inside both.
#
# Both objects already held their base BEFORE the provider call that returned index 0 of them,
# so neither provider call constructs anything -- the constructor is upstream and was never
# caught by a code probe. It is caught here or not at all: +8 of arena B is written exactly once
# with 0x81EF0800, and the value filter keeps gdb from stopping on every unrelated heap write to
# that page.
#
# Recipe notes (HANDOFF.md §6, all of these cost hours to learn):
#   - disable-randomization BEFORE run, or g_xbox_mem_offset moves and the address is wrong
#   - guest addr = host addr + g_xbox_mem_offset, still 0 at main entry, usable after `next`
#   - guest registers are C locals, not gdb-visible: never test $eip etc.
#   - SIGSEGV must be passed through, it is this project's MMIO interception mechanism
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $o = (unsigned int *)(g_xbox_mem_offset + 0x0025F3F0u)
set $p = $o + 2
printf "[AB] arena-B object at host %p (guest 0x0025F3F0)\n", $o
printf "[AB] before: +0=%08x +4=%08x +8=%08x +C=%08x +10=%08x +14=%08x\n", $o[0], $o[1], $o[2], $o[3], $o[4], $o[5]

watch *$p if *$p == 0x81EF0800
commands
  silent
  printf "\n[AB] HIT: base field became %08x at rip=%p\n", *$p, $pc
  printf "[AB] obj now: +0=%08x +4=%08x +8=%08x +C=%08x +10=%08x +14=%08x\n", $o[0], $o[1], $o[2], $o[3], $o[4], $o[5]
  bt 16
  quit
end

continue
printf "\n[AB] no write of 0x81EF0800 to guest 0x25F3F8 was observed\n"
