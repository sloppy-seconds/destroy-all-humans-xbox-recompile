# gdb Python: capture the guest state at the entry and the return of one guest routine
# call in the live game, for tools/wasm/harness.c (issue 047, docs/physics-step-plan.md
# § "wasm"). Run by tools/wasm_capture.sh. Env: CAP_FN (lifted symbol, e.g.
# sub_0012B2F0), CAP_HITS (comma list of call counts), CAP_OUT (directory).
# Writes <fn>_<hit>.{in,out}.{ram,regs} and layout.json. .ram is RAM then the
# contiguous window, 64 MB each (tools/wasm/xbox_ptr_fold.h). Between entry and return
# only the capturing thread runs (scheduler-locking), so no other thread's writes land.
import gdb, json, os
def off(): return int(gdb.parse_and_eval('(unsigned long)g_xbox_mem_offset'))
inf = lambda: gdb.selected_inferior()
def r32(va): return int.from_bytes(inf().read_memory(off() + (va & 0xffffffff), 4).tobytes(), 'little')
def g(name): return int(gdb.parse_and_eval(name)) & 0xffffffff
for s in ('SIGSEGV', 'SIGBUS', 'SIGCONT', 'SIGUSR1', 'SIGUSR2', 'SIGPIPE', 'SIGALRM'):
    gdb.execute(f'handle {s} nostop noprint pass')
gdb.execute('set pagination off'); gdb.execute('set confirm off')
gdb.execute('set disable-randomization off')   # the guest windows need their fixed host ranges
FN = os.environ['CAP_FN']; HITS = [int(x) for x in os.environ['CAP_HITS'].split(',')]
OUT = os.environ['CAP_OUT']
REGS = ('g_eax g_ecx g_edx g_esp g_ebx g_esi g_edi g_ebp g_seh_ebp g_fs_base g_eflags g_mxcsr '
        'g_fp_stack g_fp_top g_df g_fp_cmp g_fp_control_word g_fp_cc '
        'g_xmm0 g_xmm1 g_xmm2 g_xmm3 g_xmm4 g_xmm5 g_xmm6 g_xmm7 '
        'g_mm0 g_mm1 g_mm2 g_mm3 g_mm4 g_mm5 g_mm6 g_mm7').split()
def regs():
    b = b''; layout = []
    for n in REGS:
        a = int(gdb.parse_and_eval('(unsigned long)&' + n)); s = int(gdb.parse_and_eval('sizeof(' + n + ')'))
        b += inf().read_memory(a, s).tobytes(); layout.append([n, s])
    return b, layout
def snap(tag):
    f = '%s/%s.ram' % (OUT, tag)
    gdb.execute('dump binary memory %s.a %d %d' % (f, off(), off() + 0x4000000))
    gdb.execute('dump binary memory %s.b %d %d' % (f, off() + 0x80000000, off() + 0x84000000))
    os.system('cat %s.a %s.b > %s && rm %s.a %s.b' % (f, f, f, f, f))
    b, layout = regs(); open('%s/%s.regs' % (OUT, tag), 'wb').write(b)
    json.dump(layout, open(OUT + '/layout.json', 'w'))
def w32(va, v): inf().write_memory(off() + va, int(v).to_bytes(4, 'little'))
def alias_check():
    # all threads are stopped: write a marker through one view, read the other, restore
    def aliased(wva, rva):
        old_w, old_r = r32(wva), r32(rva); w32(wva, old_w ^ 0xA5A5A5A5)
        hit = r32(rva) == (old_w ^ 0xA5A5A5A5); w32(wva, old_w)
        if not hit: w32(rva, old_r)
        return hit
    x = 0x00100000
    print('ALIAS mirror7->base', aliased(0x04000000 * 7 + x, x),
          'tiled->contig', aliased(0xF0000000 + x, 0x80000000 + x),
          'contig->base', aliased(0x80000000 + x, x), flush=True)
n = [0]
class B(gdb.Breakpoint):
    def stop(self):
        n[0] += 1
        if n[0] % 500 == 0: print("HITS", n[0], flush=True)
        return n[0] in HITS
B(FN)
gdb.execute('run')
for h in HITS:
    tag = '%s_%d' % (FN, h)
    alias_check(); snap(tag + '.in')
    gdb.execute('set scheduler-locking on')
    gdb.execute('finish')
    snap(tag + '.out')
    print('CAPTURED', tag, 'esp %08x' % g('g_esp'))
    gdb.execute('set scheduler-locking off')
    if h != HITS[-1]: gdb.execute('continue')
gdb.execute("kill"); gdb.execute("quit")
