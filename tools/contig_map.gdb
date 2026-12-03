# Dump the contiguous-window allocation map from a live dah_recomp process.
#
# Why: the pushbuffer ring's real extent is the question this whole investigation
# has been stuck on (docs/apu-list-corruption.md, "the bound must be a property of
# the channel"). The channel's DMA object turned out not to exist -- see
# tools/ramht_probe.gdb -- but the ring is still a *contiguous allocation*, and
# contig_take() records every block's page count at its first page. That table is
# an external fact about the buffer, not a statistic about observed traffic, which
# is what AGENTS.md rule 10 demands.
#
# Usage: gdb -batch -x tools/contig_map.gdb -p $(pgrep -f dah_recomp)
# Read-only.

python
import gdb

inf = gdb.selected_inferior()
CONTIG_BASE = 0x80000000
CONTIG_SIZE = 64 << 20
PAGE = 4096
PAGES = CONTIG_SIZE // PAGE

used = gdb.parse_and_eval("g_contig_used")
length = gdb.parse_and_eval("g_contig_len")
high = int(gdb.parse_and_eval("g_contig_high"))

u = inf.read_memory(int(used.address), PAGES).tobytes()
ln = inf.read_memory(int(length.address), PAGES * 4).tobytes()

def pages_at(p):
    return int.from_bytes(ln[p * 4:p * 4 + 4], "little")

print("contiguous window: base=0x%08X size=%u MB high-water=%u KB"
      % (CONTIG_BASE, CONTIG_SIZE >> 20, high >> 10))

n = 0
p = 0
blocks = []
while p < PAGES:
    lp = pages_at(p)
    if lp:
        blocks.append((p, lp))
        p += lp
    else:
        p += 1
print("blocks: %d" % len(blocks))
for p, lp in blocks:
    n += 1
    va = CONTIG_BASE + p * PAGE
    phys = p * PAGE
    size = lp * PAGE
    print("  #%4d phys=0x%08X va=0x%08X size=%9u (0x%X) pages=%u"
          % (n, phys, va, size, size, lp))
end
