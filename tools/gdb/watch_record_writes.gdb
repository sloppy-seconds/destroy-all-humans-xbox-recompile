# Who writes the record block at guest 0x8207C800, and is +8 ever written at all?
#
# Established before this script (fr1/fr2, bottom-up placement):
#   the fatal loop instance is   obj=8207C800 bound=32 h0=820D9400 h4=820D9430 h8=8207C7C4 hC=00000020
#   h0/h4 are a valid adjacent pair (0x30 apart, inside the farm arena) and hC=32 is a plausible
#   count, so the record is NOT uninitialised garbage -- only +8 is wrong, and +8 is the field the
#   table installer sub_0019EAE0 writes in healthy records ([TBL] healthy record table installed:
#   8176E008 = 8176E550). That installer ran 69,398 times and never wrote anywhere in
#   8207C800..8207C900.
#
# So there are two possibilities and this script tells them apart:
#   (a) +8 IS written at runtime by something other than the installer  -> a writer-order bug
#   (b) +8 is NEVER written: 0x8207C7C4 is data that came in with the package load and the
#       installer simply never visited this record -> the container list omits it
# (b) is the interesting one: it means the record exists but is not registered anywhere.
#
# Same preamble recipe as watch_arena_b.gdb (see its header; each line cost hours):
#   disable-randomization off, pass SIGSEGV through (MMIO), read g_xbox_mem_offset after `next`.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $r = (unsigned int *)(g_xbox_mem_offset + 0x8207C800u)
set $n = 0
printf "[RW] record block at host %p (guest 0x8207C800)\n", $r
printf "[RW] at-start: +0=%08x +4=%08x +8=%08x +C=%08x\n", $r[0], $r[1], $r[2], $r[3]

# Zero writes are arena memsets; they are noise. Only real values matter.
# Three watchpoints only: x86 has four hardware debug registers and a fifth would silently
# fall back to software watching, which makes the whole program crawl.
watch -l $r[0] if $r[0] != 0 && $n < 60
commands
  silent
  set $n = $n + 1
  printf "[RW] +%d <- %08x  (hit %d)\n", 0, $r[0], $n
  bt 5
  continue
end

watch -l $r[1] if $r[1] != 0 && $n < 60
commands
  silent
  set $n = $n + 1
  printf "[RW] +%d <- %08x  (hit %d)\n", 4, $r[1], $n
  bt 5
  continue
end

watch -l $r[2] if $r[2] != 0 && $n < 60
commands
  silent
  set $n = $n + 1
  printf "[RW] +%d <- %08x  (hit %d)\n", 8, $r[2], $n
  bt 5
  continue
end

watch -l $r[3] if $r[3] != 0 && $n < 60
commands
  silent
  set $n = $n + 1
  printf "[RW] +%d <- %08x  (hit %d)\n", 12, $r[3], $n
  bt 5
  continue
end

# -batch exits when the script ends unless told to resume (watch_arena_b.gdb does the same).
continue
printf "\n[RW] run ended after %d non-zero writes; +0=%08x +4=%08x +8=%08x +C=%08x\n", \
       $n, $r[0], $r[1], $r[2], $r[3]
