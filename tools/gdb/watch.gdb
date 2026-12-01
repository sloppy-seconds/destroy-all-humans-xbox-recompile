# Catch the writer of consumer->[0x14] (guest 0x811F1114, arena base).
# g_xbox_mem_offset is only assigned at src/main.c:707, so arm after that.
# disable-randomization must be OFF: gdb's default (on) makes the pinned
# MAP_FIXED guest-window allocations fail with ENOMEM, and then hardware
# watchpoints cannot be installed. tools/esp-scan.sh already records this.
set disable-randomization off
handle SIGSEGV nostop noprint pass
break main.c:707
run
next
printf "g_xbox_mem_offset = %p\n", (void *)g_xbox_mem_offset
set $w = (unsigned int *)(g_xbox_mem_offset + 0x811F1114)
printf "watching host %p for guest 0x811F1114\n", $w
watch *$w if *$w == 0x8207C800
continue
printf "\n=== WRITE CAUGHT ===\n"
printf "new value = %x\n", *$w
bt 14
info registers eax ecx edx ebx esi edi esp
printf "\n--- guest frame (translated through g_xbox_mem_offset) ---\n"
printf "g_ebp=%x g_esp=%x\n", g_ebp, g_esp
printf "guest ebp+0x08..0x18 (ebp+0xC shift, ebp+0x10 mask base):\n"
x/4wx (unsigned int *)(g_xbox_mem_offset + (unsigned int)g_ebp + 8)
printf "guest esp+0x00..0x1c (esp+0x10, esp+0x14 are descriptor ptrs):\n"
x/8wx (unsigned int *)(g_xbox_mem_offset + (unsigned int)g_esp)
printf "consumer 0x811F1100 +0x00..0x28:\n"
x/11wx (unsigned int *)(g_xbox_mem_offset + 0x811F1100u)
printf "arena 0x8207C800 +0x00..0x28 (should be records, found palette):\n"
x/11wx (unsigned int *)(g_xbox_mem_offset + 0x8207C800u)
