# Read the NV2A PRAMIN aperture out of a live dah_recomp process.
#
# Why this exists: every earlier RAMIN search looked in guest RAM (the 64 MB at
# 0x80000000) and found nothing, and concluded the RAMIN base was undiscoverable.
# xemu says where it is. references/xemu-src/hw/xbox/nv2a/nv2a.c maps the 1 MB
# RAMIN region at BAR0 + 0x700000 -- the PRAMIN aperture, the commented-out
# `ENTRY(PRAMIN, pramin, 0x700000, 0x100000)` in its block table. On Xbox BAR0 is
# the register aperture at 0xFD000000, so RAMIN is guest VA 0xFD700000 and the
# channel USER area is 0xFD800000 (which is what the toolkit already polls for
# DMA_PUT/DMA_GET at +0x40/+0x44). The toolkit leaves blocktable index 19
# (NV_PRAMIN) as a hole, so nothing ever read it.
#
# Usage: gdb -batch -x tools/ramht_probe.gdb -p $(pgrep -f dah_recomp)
# Read-only: no inferior function calls, no memory writes.

python
import gdb

inf = gdb.selected_inferior()

def word(addr):
    return int.from_bytes(inf.read_memory(addr, 4), "little")

def block(addr, n):
    return inf.read_memory(addr, n).tobytes()

base = int(gdb.parse_and_eval("g_nv2a_memory"))
if base == 0:
    print("g_nv2a_memory is NULL - the NV2A aperture is not mapped yet")
else:
    print("aperture host base = 0x%x  (guest VA 0xFD000000)" % base)

    # Offsets are BAR0 offsets, i.e. guest VA - 0xFD000000.
    PFIFO_RAMIN = 0x002204
    PFIFO_RAMHT = 0x002210
    CACHE1_INSTANCE = 0x00322C
    CACHE1_PUT = 0x003240
    CACHE1_GET = 0x003244
    CACHE1_SUBROUTINE = 0x00324C
    USER_PUT = 0x800040
    USER_GET = 0x800044
    PRAMIN = 0x700000

    for name, off in (("PFIFO_RAMIN(0x204)", PFIFO_RAMIN),
                      ("PFIFO_RAMHT(0x210)", PFIFO_RAMHT),
                      ("CACHE1_DMA_INSTANCE(0x122C)", CACHE1_INSTANCE),
                      ("CACHE1_DMA_PUT(0x1240)", CACHE1_PUT),
                      ("CACHE1_DMA_GET(0x1244)", CACHE1_GET),
                      ("CACHE1_SUBROUTINE(0x124C)", CACHE1_SUBROUTINE),
                      ("USER_DMA_PUT", USER_PUT),
                      ("USER_DMA_GET", USER_GET)):
        print("  %-30s = 0x%08X" % (name, word(base + off)))

    # xemu's decode of NV_PFIFO_RAMHT (nv2a_regs.h masks, pfifo.c:518).
    ramht = word(base + PFIFO_RAMHT)
    ramht_base = ((ramht & 0x000001F0) >> 4) << 12
    ramht_size = 1 << (((ramht & 0x00030000) >> 16) + 12)
    ramht_search = (ramht & 0x03000000) >> 24
    print("  RAMHT decode: base_off=0x%X size=%u search=%u (entries=%u)"
          % (ramht_base, ramht_size, ramht_search, 16 << ramht_search))

    # Is anything at all in the 1 MB PRAMIN aperture?
    win = 0x100000
    data = block(base + PRAMIN, win)
    nz = 0
    first = []
    for i in range(0, win, 4):
        v = int.from_bytes(data[i:i + 4], "little")
        if v:
            nz += 1
            if len(first) < 48:
                first.append((i, v))
    print("  PRAMIN aperture 0x700000..0x800000: %d non-zero dwords" % nz)
    for i, v in first:
        print("    +0x%06X (guest 0xFD%06X) = 0x%08X" % (i, 0x700000 + i, v))

    # DMA objects: flags dword with NV_DMA_IN_MEMORY_CLASS (0x3d) in bits 11:0.
    objs = 0
    for i in range(0, win - 12, 4):
        flags = int.from_bytes(data[i:i + 4], "little")
        if (flags & 0xFFF) != 0x3D:
            continue
        limit = int.from_bytes(data[i + 4:i + 8], "little")
        frame = int.from_bytes(data[i + 8:i + 12], "little")
        objs += 1
        if objs <= 40:
            print("  [obj] +0x%06X handle=0x%X flags=%08X limit=%08X frame=%08X"
                  % (i, i, flags, limit, frame))
    print("  DMA objects (class 0x3d) in PRAMIN: %d" % objs)

    # RAMHT entries: 8 bytes each, word0 = handle, word1 = context.
    ent = 16 << ramht_search
    shown = 0
    for e in range(ent):
        off = ramht_base + e * 8
        if off + 8 > win:
            break
        handle = int.from_bytes(data[off:off + 4], "little")
        ctx = int.from_bytes(data[off + 4:off + 8], "little")
        if not (handle or ctx):
            continue
        shown += 1
        if shown <= 64:
            inst = (ctx & 0x0000FFFF) << 4
            print("  [ramht] #%u handle=0x%08X ctx=%08X inst=0x%X engine=%u "
                  "chid=%u valid=%u"
                  % (e, handle, ctx, inst, (ctx & 0x00030000) >> 16,
                     (ctx & 0x1F000000) >> 24, 1 if ctx & 0x80000000 else 0))
    print("  RAMHT entries populated: %d of %u" % (shown, ent))

    # If CACHE1_DMA_INSTANCE names an instance, resolve it in PRAMIN the way
    # xemu's nv_dma_load would (instance is already the byte offset).
    inst = word(base + CACHE1_INSTANCE) & 0xFFFFF
    if inst and inst + 12 <= win:
        flags = int.from_bytes(data[inst:inst + 4], "little")
        limit = int.from_bytes(data[inst + 4:inst + 8], "little")
        frame = int.from_bytes(data[inst + 8:inst + 12], "little")
        print("  CACHE1 instance 0x%X -> flags=%08X limit=%08X frame=%08X"
              % (inst, flags, limit, frame))
end
