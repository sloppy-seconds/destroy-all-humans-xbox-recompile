# Attach-mode hardware watchpoint on a guest address, for the fault where a live
# DSOUND object is found holding ARGB pixels.
#
#   gdb -p $(pgrep -x dah_recomp) -x tools/watch_clobber.gdb -batch
#
# Guest VA comes from DAH_GVA (default 0x80D580F4, the channel object that reads
# as pixels at the fault). Stops only when the word turns pixel-shaped, so the
# legitimate writes to the object do not drown the one that matters.
#
# On a hit it also prints the rasteriser's render-target state, because the
# writer turned out to be put_pixel(): the question is no longer who writes, it
# is why surface_index() pointed at this address.
#
# Attach only. `gdb --args run` makes the recompiler die in early init.
set pagination off
set height 0
set disable-randomization off
# The recompiler emulates MMIO by letting stores into the apertures fault and
# servicing them in its own handler, so SIGSEGV is a normal, expected signal
# here -- hundreds a second. Without this gdb stops on the first one and detaches.
handle SIGSEGV nostop noprint pass
handle SIGBUS nostop noprint pass
handle SIGTRAP nostop noprint pass

set $dah_gva = 0x80D580F4

set $dah_host = (unsigned int *)((char *)g_xbox_mem_offset + $dah_gva)
printf "WATCH host=%p guest=0x%08X\n", $dah_host, $dah_gva

watch *$dah_host if *$dah_host > 0x80000000
commands
  printf "\n=== CLOBBER guest=0x%08X value=0x%08X ===\n", $dah_gva, *$dah_host
  printf "--- thread %d ---\n", $_thread
  bt 20
  printf "s_surface=0x%08X color_offset=0x%08X pitch=%u format=0x%08X\n", \
    (unsigned)((uint8_t*)s_surface - (char*)g_xbox_mem_offset), \
    s_gpu.color_offset, s_gpu.pitch, s_gpu.format
  printf "clip x=%u y=%u w=%u h=%u  swz_on=%d zeta_offset=0x%08X\n", \
    s_gpu.clip_x, s_gpu.clip_y, s_gpu.clip_w, s_gpu.clip_h, s_swz_on, s_gpu.zeta_offset
  printf "drawn_offset=0x%08X drawn_pitch=%u drawn_w=%u drawn_h=%u\n", \
    s_gpu.drawn_offset, s_gpu.drawn_pitch, s_gpu.drawn_w, s_gpu.drawn_h
  printf "=== end ===\n\n"
  continue
end

continue
