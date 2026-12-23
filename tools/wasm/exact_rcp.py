"""Write a copy of recomp_types.h whose rcpss/rsqrtss (scalar and packed) are the exact
forms the toolkit uses off x86 -- what the wasm build gets -- so a native build can be
compared with wasm bit for bit (issue 047; the hardware estimates differ by CPU vendor).
   exact_rcp.py <in recomp_types.h> <out>"""
import sys
s = open(sys.argv[1]).read()
guard = '#if defined(_M_IX86) || defined(_M_X64) || defined(__i386__) || defined(__x86_64__)\n'
for f in ('_mm_rcp_ss', '_mm_rsqrt_ss'):
    old = guard + '    return _mm_cvtss_f32(%s(' % f
    assert s.count(old) == 1, f
    s = s.replace(old, '#if 0 /* exact_rcp.py */\n    return _mm_cvtss_f32(%s(' % f)
for name, intrin, scalar in (('XMM_RSQRT', '_mm_rsqrt_ps', 'recomp_rsqrtss'), ('XMM_RCP', '_mm_rcp_ps', 'recomp_rcpss')):
    old = [l for l in s.split('\n') if l.startswith('RECOMP_XMM_INTRIN1(%s,' % name)]
    assert len(old) == 1 and intrin in old[0], name
    s = s.replace(old[0], 'static inline RecompXmm %s(RecompXmm a, RecompXmm b) { RecompXmm r; int i; (void)a; '
                  'for (i = 0; i < 4; i++) r.f[i] = %s(b.f[i]); return r; } /* exact_rcp.py */' % (name, scalar))
open(sys.argv[2], 'w').write(s)
