# What span was the page allocator 0x0025E45C given?
#
# Established (rgn1): 0025E45C is a 4 KB page allocator bumping linearly from 0x81E98000,
# 1291 grants of 0x1000, no gap across the farm arena's span. Grant #510 = 0x8207C000..0x8207D000,
# and carve block #6 (the dispatcher's record array) starts at 0x8207C800 -- the middle of it.
# The farm arena is 0x81DFA800..0x827FA800, so 0x81E98000 sits 928 KB INSIDE the arena.
#
# The open question is whether anything ever told this allocator where the arena begins.
# Its known fields are only +00 (vtable-ish 002338D8), +04 (0x81DFA000), +08 limit, +0C cursor,
# +10 remaining -- no obvious base. So dump the whole object and look for a declared span:
# a value near 0x81E98000 (its first grant) or near 0x81DFA800 (the arena base) would say whether
# it was bounded to a sub-span it is escaping, or handed the arena blind.
#
# Preamble recipe as in watch_arena_b.gdb.
set disable-randomization off
set confirm off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next

set $s = (unsigned int *)(g_xbox_mem_offset + 0x0025E45Cu)
set $n = 0
printf "[OBJ] page allocator at host %p (guest 0x0025E45C)\n", $s

# Dump the object the first time its cursor lands in the disputed page, and again at the
# arena base range, so the declared span can be read off a live instance.
watch -l $s[3] if $s[3] >= 0x8207C000 && $s[3] < 0x8207D100 && $n < 3
commands
  silent
  set $n = $n + 1
  printf "\n[OBJ] === dump %d: cursor=%08x ===\n", $n, $s[3]
  echo [OBJ] +00..+3C:
  x/16wx $s
  echo [OBJ] +40..+7C:
  x/16wx $s+16
  echo [OBJ] +80..+BC:
  x/16wx $s+32
  echo [OBJ] +C0..+FC:
  x/16wx $s+48
  continue
end

# Also catch the object being set up at all: first non-zero write anywhere in its first 0x20 bytes.
set $m = 0
watch -l $s[1] if $s[1] != 0 && $m < 6
commands
  silent
  set $m = $m + 1
  printf "[OBJ] +04 <- %08x  (write %d)\n", $s[1], $m
  bt 5
  continue
end

continue
printf "\n[OBJ] run ended: %d cursor dumps, %d writes to +04\n", $n, $m
