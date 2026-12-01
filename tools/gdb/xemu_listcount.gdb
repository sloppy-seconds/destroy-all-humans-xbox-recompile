# What size is the list on hardware?
#
# docs 4l: our run iterates the sub_000F30A0 producer 3 times where hardware makes 9-17 calls. The
# loop at guest 0x000DEBB7 reads the count directly:
#
#     ebx = eax;                 ; eax = the list
#     eax = MEM32(ebx);          ; <-- the element count
#     ebp = ebx + 4;             ; first element
#     ecx = ebx + eax*4 + 4;     ; end pointer
#
# Ours is 3. This prints hardware's, and the list address so the two can be compared structurally.
# If hardware's count is also small, the 3-vs-17 gap is elsewhere and this whole branch is closed.
set confirm off
set pagination off
target remote localhost:1234

set $n = 0
break *0x000DEBB7
commands
  silent
  set $n = $n + 1
  if $n <= 200
    printf "[COUNT] %3d list=%08x count=%u\n", $n, $eax, *(unsigned int *)$eax
  end
  continue
end

continue
