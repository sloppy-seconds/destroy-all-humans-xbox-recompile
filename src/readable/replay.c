/*
 * Capture and replay: verify a readable routine in seconds, without running the game.
 *
 * DAH_READABLE=capture  (a live run, any route)
 *   For each routine enabled (DAH_READABLE_ONLY, else every registered one), a
 *   sample of real calls is stored in DAH_REPLAY_DIR: the whole guest RAM as it
 *   was on entry (4 KB pages, stored once by content), every per-thread register
 *   the lifted code reads, and what the live lifted call produced (registers, and
 *   a hash of every page after it). Calls 1, 2, 4, 8, ... are taken, so the sample
 *   spreads over the run, up to DAH_CAPTURE_CALLS per routine (default 24). The
 *   game keeps running the lifted code: capture changes nothing it computes.
 *
 * DAH_CAPTURE_VAS=0xVA,...  (with DAH_READABLE=capture) also captures routines that
 *   have no readable version yet, up to 256: a corpus recorded once, so a routine
 *   written later is checked by replay alone, without running the game again.
 *
 * DAH_READABLE=replay   (no game: main.c calls dah_readable_replay_main after the
 *   kernel and memory are set up, before the title starts)
 *   For every stored call of each routine (DAH_READABLE_ONLY to restrict), each in
 *   its own forked process, from the stored RAM and registers:
 *     L  the lifted code;
 *     L2 the lifted code again: must equal L (else the call is not replayable:
 *        it depends on something outside RAM and registers);
 *     R  the readable glue: must equal L;
 *     B  the readable glue with its result corrupted (the negative control):
 *        must differ from L, or the comparison is blind.
 *   L is also checked against the live run's own result (registers, and the pages
 *   the replay wrote): a call whose replay does not do what the live call did is
 *   counted unfaithful and not used. Compared, as in shadow-all: esp, ebx esi edi
 *   ebp, the result channel (eax / al / ST0 and the x87 depth), and every byte of
 *   guest RAM except the routine's own stack frame below its final esp.
 *
 * Output: "[REPLAY]" lines, one per routine:
 *   [REPLAY] 0x0005BEB0 spring_step cases=24 usable=24 pass=24 mismatch=0
 *            unfaithful=0 nondet=0 crash=0 break=24/24 VERDICT=PASS
 *   and up to 3 mismatch reports per routine. Exit status 0 only if every
 *   routine asked for has VERDICT=PASS.
 *
 * Limits: replay sees only guest RAM and the thread's registers. A routine that
 * reads host-side state (kernel objects, allocation tables, devices) or waits on
 * another thread cannot be replayed: it shows as nondet/unfaithful/crash/hang,
 * and needs the live shadow run instead. A rare path the sample never took is
 * not checked: the live batch run (tools/readable_check.py) stays the gate.
 */
#ifdef _WIN32
/* Replay needs fork, mmap and shared mappings, none of which are available in
 * the MinGW build.  Keep the entry points so the registry and main still link;
 * capture executes the lifted routine and replay reports an explicit error. */
#include "readable.h"
#include <stdio.h>

extern const ReadableRoutine *dah_readable_routine_at(int i);

void dah_readable_capture_call(int i)
{
    dah_readable_routine_at(i)->lifted();
}

guest_fn dah_replay_capture_lookup(uint32_t va)
{
    (void)va;
    return 0;
}

int dah_readable_replay_main(void)
{
    fprintf(stderr, "Warning: [REPLAY] capture/replay requires POSIX mmap and fork; not available on Windows\n");
    return 2;
}
#else
#define _GNU_SOURCE
#include "readable.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define RECOMP_GENERATED_CODE 1   /* the MMX registers are declared for generated code only */
#include "recomp_types.h"

extern void *xbox_GetMemoryBase(void);
extern size_t xbox_GetMappedSize(void);

/* registry.c */
const ReadableRoutine *dah_readable_routine_at(int i);
int dah_readable_routine_count(void);
int dah_readable_enabled(int i);

#define PAGE 4096u
#define FRAME_WINDOW 0x10000u   /* the callee's frame, below its final esp: scratch */
#define CONTIG_BASE 0x80000000u /* kernel.h XBOX_CONTIG_BASE: the heap lives here, */
#define CONTIG_SIZE 0x04000000u /* a separate mapping, not a mirror of RAM */
extern uint32_t g_xbox_region_base;    /* xbox_memory_layout.h */
#define KDATA_OFF 0x00040000u          /* XBOX_REGION_KDATA_OFF: the runtime's kernel
                                          data page, which a host timer writes
                                          (KeTickCount): never compared */

/* The pages a case holds: guest RAM, then the contiguous window. */
static size_t ram_pages(void) { return xbox_GetMappedSize() / PAGE; }
static size_t all_pages(void) { return ram_pages() + CONTIG_SIZE / PAGE; }
static uint32_t page_va(size_t p)
{
    size_t nr = ram_pages();
    return p < nr ? (uint32_t)(p * PAGE) : CONTIG_BASE + (uint32_t)((p - nr) * PAGE);
}
static uint8_t *page_ptr(size_t p) { return GUEST(uint8_t, page_va(p)); }
static int page_ignored(size_t p) { return page_va(p) == g_xbox_region_base + KDATA_OFF; }

/* ---- the thread's register file, everything the lifted code reads ---- */
typedef struct {
    uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp, seh_ebp, eflags, fs_base, mxcsr;
    int32_t df, fp_top, fp_cmp;
    uint16_t fp_cw, fp_cc;
    double fp[8];
    RecompXmm xmm[8];
    RecompMmx mm[8];
} CpuState;

static void cpu_save(CpuState *c)
{
    c->eax = g_eax; c->ecx = g_ecx; c->edx = g_edx; c->ebx = g_ebx; c->esi = g_esi;
    c->edi = g_edi; c->ebp = g_ebp; c->esp = g_esp; c->seh_ebp = g_seh_ebp;
    c->eflags = g_eflags; c->fs_base = g_fs_base; c->mxcsr = g_mxcsr;
    c->df = g_df; c->fp_top = g_fp_top; c->fp_cmp = g_fp_cmp;
    c->fp_cw = g_fp_control_word; c->fp_cc = g_fp_cc;
    memcpy(c->fp, g_fp_stack, sizeof c->fp);
    c->xmm[0] = g_xmm0; c->xmm[1] = g_xmm1; c->xmm[2] = g_xmm2; c->xmm[3] = g_xmm3;
    c->xmm[4] = g_xmm4; c->xmm[5] = g_xmm5; c->xmm[6] = g_xmm6; c->xmm[7] = g_xmm7;
    c->mm[0] = g_mm0; c->mm[1] = g_mm1; c->mm[2] = g_mm2; c->mm[3] = g_mm3;
    c->mm[4] = g_mm4; c->mm[5] = g_mm5; c->mm[6] = g_mm6; c->mm[7] = g_mm7;
}

static void cpu_load(const CpuState *c)
{
    g_eax = c->eax; g_ecx = c->ecx; g_edx = c->edx; g_ebx = c->ebx; g_esi = c->esi;
    g_edi = c->edi; g_ebp = c->ebp; g_esp = c->esp; g_seh_ebp = c->seh_ebp;
    g_eflags = c->eflags; g_fs_base = c->fs_base; g_mxcsr = c->mxcsr;
    g_df = c->df; g_fp_top = c->fp_top; g_fp_cmp = c->fp_cmp;
    g_fp_control_word = c->fp_cw; g_fp_cc = c->fp_cc;
    memcpy(g_fp_stack, c->fp, sizeof c->fp);
    g_xmm0 = c->xmm[0]; g_xmm1 = c->xmm[1]; g_xmm2 = c->xmm[2]; g_xmm3 = c->xmm[3];
    g_xmm4 = c->xmm[4]; g_xmm5 = c->xmm[5]; g_xmm6 = c->xmm[6]; g_xmm7 = c->xmm[7];
    g_mm0 = c->mm[0]; g_mm1 = c->mm[1]; g_mm2 = c->mm[2]; g_mm3 = c->mm[3];
    g_mm4 = c->mm[4]; g_mm5 = c->mm[5]; g_mm6 = c->mm[6]; g_mm7 = c->mm[7];
}

/* ---- the case file ---- */
#define CASE_MAGIC "DAHCASE1"
typedef struct {
    char magic[8];
    uint32_t va, ret, npages, page;
    uint64_t seq;               /* which call of the routine this was (1-based) */
    CpuState in, out;           /* entry state; the live lifted call's exit state */
} CaseHdr;                      /* then uint64 before[npages], uint64 after[npages] */

/* Page hash: 0 means an all-zero page (not stored). */
static uint64_t page_hash(const uint8_t *p)
{
    const uint64_t *w = (const uint64_t *)p;
    uint64_t h = 0x9E3779B97F4A7C15ull, any = 0;
    for (unsigned i = 0; i < PAGE / 8; i++) {
        any |= w[i];
        h = (h ^ w[i]) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 29;
    }
    if (!any) return 0;
    return h ? h : 1;
}

/* ---- the page store: pages.bin (contents), pages.idx (hash, offset) ---- */
typedef struct { uint64_t h, off; } PageRef;
static PageRef *s_tab;            /* open addressing on h */
static size_t s_tab_cap, s_tab_n;
static int s_pages_fd = -1;
static FILE *s_idx;
static uint64_t s_pages_end;
static char s_dir[512];

static uint64_t *tab_find(uint64_t h)
{
    size_t k = (size_t)(h * 0x9E3779B97F4A7C15ull >> 20) & (s_tab_cap - 1);
    while (s_tab[k].h && s_tab[k].h != h) k = (k + 1) & (s_tab_cap - 1);
    return &s_tab[k].h;
}

static void tab_put(uint64_t h, uint64_t off)
{
    if ((s_tab_n + 1) * 2 > s_tab_cap) {
        PageRef *old = s_tab;
        size_t oc = s_tab_cap;
        s_tab_cap = s_tab_cap ? s_tab_cap * 2 : 1u << 16;
        s_tab = calloc(s_tab_cap, sizeof *s_tab);
        s_tab_n = 0;
        for (size_t i = 0; i < oc; i++)
            if (old[i].h) tab_put(old[i].h, old[i].off);
        free(old);
    }
    uint64_t *slot = tab_find(h);
    if (!*slot) { *slot = h; slot[1] = off; s_tab_n++; }
}

static int store_open(int writing)
{
    char p[600];
    const char *d = getenv("DAH_REPLAY_DIR");
    if (!d || !d[0]) {
        fprintf(stderr, "Warning: [REPLAY] DAH_REPLAY_DIR is not set\n");
        return 0;
    }
    snprintf(s_dir, sizeof s_dir, "%s", d);
    mkdir(s_dir, 0755);
    snprintf(p, sizeof p, "%s/cases", s_dir);
    mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/pages.bin", s_dir);
    s_pages_fd = open(p, writing ? O_RDWR | O_CREAT : O_RDONLY, 0644);
    if (s_pages_fd < 0) {
        fprintf(stderr, "Warning: [REPLAY] cannot open %s: %s\n", p, strerror(errno));
        return 0;
    }
    if (writing && flock(s_pages_fd, LOCK_EX | LOCK_NB) != 0) {
        fprintf(stderr, "Warning: [REPLAY] %s is in use by another capture\n", s_dir);
        return 0;
    }
    s_pages_end = (uint64_t)lseek(s_pages_fd, 0, SEEK_END);
    if (!s_tab) {                 /* the table exists before the first lookup */
        s_tab_cap = 1u << 16;
        s_tab = calloc(s_tab_cap, sizeof *s_tab);
    }
    snprintf(p, sizeof p, "%s/pages.idx", s_dir);
    {
        FILE *f = fopen(p, "rb");
        PageRef r;
        if (f) {
            while (fread(&r, sizeof r, 1, f) == 1)
                if (r.off + PAGE <= s_pages_end) tab_put(r.h, r.off);
            fclose(f);
        }
    }
    if (writing && !(s_idx = fopen(p, "ab"))) return 0;
    return 1;
}

static void store_page(uint64_t h, const uint8_t *p)
{
    if (!h || *tab_find(h)) return;
    if (pwrite(s_pages_fd, p, PAGE, (off_t)s_pages_end) != (ssize_t)PAGE) return;
    PageRef r = { h, s_pages_end };
    fwrite(&r, sizeof r, 1, s_idx);
    tab_put(h, s_pages_end);
    s_pages_end += PAGE;
}

static int load_page(uint64_t h, uint8_t *dst)
{
    if (!h) { memset(dst, 0, PAGE); return 1; }
    uint64_t *slot = tab_find(h);
    if (!*slot) return 0;
    return pread(s_pages_fd, dst, PAGE, (off_t)slot[1]) == (ssize_t)PAGE;
}

/* ================================================================ capture */

#define EXTRA_MAX 256
static uint32_t s_extra_va[EXTRA_MAX];
static guest_fn s_extra_fn[EXTRA_MAX];
static int s_nextra = -1;
static void capture_slot(int slot, uint32_t va, guest_fn lifted, uint32_t ret, const char *name);

static pthread_mutex_t s_cap_mu = PTHREAD_MUTEX_INITIALIZER;
static int s_cap_ok = -1, s_cap_budget = 24;
static uint64_t *s_cap_seen, *s_cap_next;
static int *s_cap_taken;

static int capture_open(void)
{
    if (s_cap_ok >= 0) return s_cap_ok;
    s_cap_ok = 0;
    if (!store_open(1)) return 0;
    const char *b = getenv("DAH_CAPTURE_CALLS");
    if (b && b[0]) s_cap_budget = atoi(b);
    int n = dah_readable_routine_count() + EXTRA_MAX;
    s_cap_seen = calloc((size_t)n, sizeof *s_cap_seen);
    s_cap_next = calloc((size_t)n, sizeof *s_cap_next);
    s_cap_taken = calloc((size_t)n, sizeof *s_cap_taken);
    for (int i = 0; i < n; i++) s_cap_next[i] = 1;
    fprintf(stderr, "[REPLAY] capture into %s: up to %d calls per routine, %zu MB of RAM and the "
            "%u MB contiguous window each (pages stored once)\n", s_dir, s_cap_budget,
            xbox_GetMappedSize() >> 20, CONTIG_SIZE >> 20);
    s_cap_ok = 1;
    return 1;
}

/* A routine's call under DAH_READABLE=capture: the game always gets the lifted
 * code; some calls are stored first. */
void dah_readable_capture_call(int i)
{
    const ReadableRoutine *rt = dah_readable_routine_at(i);
    capture_slot(i, rt->va, rt->lifted, rt->ret, rt->name);
}

static void capture_extra(int k)
{
    char name[24];
    snprintf(name, sizeof name, "sub_%08X", s_extra_va[k]);
    capture_slot(dah_readable_routine_count() + k, s_extra_va[k], s_extra_fn[k], 0xFFFFFFFFu, name);
}
/* 256 trampolines, slot (h * 8 + l): the index is arithmetic, not a pasted token (a
 * pasted "010" is octal 8 but "100" is decimal 100: slots past 63 went wrong). */
#define XT(h, l) static void xtramp_##h##_##l(void) { capture_extra((h) * 8 + (l)); }
#define XT8(h) XT(h,0) XT(h,1) XT(h,2) XT(h,3) XT(h,4) XT(h,5) XT(h,6) XT(h,7)
XT8(0) XT8(1) XT8(2) XT8(3) XT8(4) XT8(5) XT8(6) XT8(7) XT8(8) XT8(9) XT8(10) XT8(11)
XT8(12) XT8(13) XT8(14) XT8(15) XT8(16) XT8(17) XT8(18) XT8(19) XT8(20) XT8(21) XT8(22)
XT8(23) XT8(24) XT8(25) XT8(26) XT8(27) XT8(28) XT8(29) XT8(30) XT8(31)
#define XR(h, l) xtramp_##h##_##l,
#define XR8(h) XR(h,0) XR(h,1) XR(h,2) XR(h,3) XR(h,4) XR(h,5) XR(h,6) XR(h,7)
static const guest_fn k_xtramps[EXTRA_MAX] = {
    XR8(0) XR8(1) XR8(2) XR8(3) XR8(4) XR8(5) XR8(6) XR8(7) XR8(8) XR8(9) XR8(10) XR8(11)
    XR8(12) XR8(13) XR8(14) XR8(15) XR8(16) XR8(17) XR8(18) XR8(19) XR8(20) XR8(21) XR8(22)
    XR8(23) XR8(24) XR8(25) XR8(26) XR8(27) XR8(28) XR8(29) XR8(30) XR8(31)
};
_Static_assert(sizeof k_xtramps / sizeof k_xtramps[0] == EXTRA_MAX, "one trampoline per slot");

/* For dah_readable_lookup under DAH_READABLE=capture: a routine named in
 * DAH_CAPTURE_VAS that is not registered. First call on the boot thread. */
guest_fn dah_replay_capture_lookup(uint32_t va)
{
    extern recomp_func_t recomp_lookup(uint32_t xbox_va);
    if (s_nextra < 0) {
        const char *v = getenv("DAH_CAPTURE_VAS");
        char buf[8192], *tok, *save = NULL;
        s_nextra = 0;
        if (v && v[0]) {
            snprintf(buf, sizeof buf, "%s", v);
            for (tok = strtok_r(buf, ", ", &save); tok; tok = strtok_r(NULL, ", ", &save)) {
                uint32_t a = (uint32_t)strtoul(tok, NULL, 16);
                guest_fn f = (guest_fn)recomp_lookup(a);
                if (!f) { fprintf(stderr, "Warning: [REPLAY] DAH_CAPTURE_VAS: no lifted routine at 0x%08X\n", a); continue; }
                if (s_nextra == EXTRA_MAX) { fprintf(stderr, "Warning: [REPLAY] DAH_CAPTURE_VAS: more than %d routines; the rest are not captured\n", EXTRA_MAX); break; }
                s_extra_va[s_nextra] = a; s_extra_fn[s_nextra] = f; s_nextra++;
            }
            fprintf(stderr, "[REPLAY] DAH_CAPTURE_VAS: %d routines without a readable version\n", s_nextra);
        }
    }
    for (int k = 0; k < s_nextra; k++)
        if (s_extra_va[k] == va) return k_xtramps[k];
    return 0;
}

static void capture_slot(int i, uint32_t va, guest_fn lifted, uint32_t ret, const char *name)
{
    uint8_t *base = (uint8_t *)xbox_GetMemoryBase();
    size_t size = xbox_GetMappedSize(), np = all_pages();
    CaseHdr hd;
    uint64_t seq;

    if (pthread_mutex_trylock(&s_cap_mu) != 0) { lifted(); return; }
    /* DAH_CAPTURE_DENSE=1 also captures every call from #17 on, bounded by
     * the budget: the power-of-two spread can miss a call whose state only
     * appears late in a run (a second heap, a late level). */
    static int dense = -1;
    if (dense < 0)
        dense = getenv("DAH_CAPTURE_DENSE") ? 1 : 0;
    if (!capture_open() || !base || s_cap_taken[i] >= s_cap_budget) {
        pthread_mutex_unlock(&s_cap_mu);
        lifted();
        return;
    }
    uint64_t seq_probe = ++s_cap_seen[i];
    int want = (seq_probe == s_cap_next[i]) || (dense && seq_probe >= 17);
    if (!want || (seq = seq_probe) == 0 || g_esp >= size) {
        pthread_mutex_unlock(&s_cap_mu);
        lifted();
        return;
    }
    s_cap_next[i] *= 2;
    {
        /* The lock covers the page store only. Held across the call, a routine that
         * runs for the rest of the game (one called from start-up does) kept every
         * other capture out. Nested captures run inside the call, so each capture
         * has its own hash buffer. */
        uint64_t *hb = malloc(np * 2 * sizeof *hb);
        if (!hb) { pthread_mutex_unlock(&s_cap_mu); lifted(); return; }
        memset(&hd, 0, sizeof hd);
        memcpy(hd.magic, CASE_MAGIC, 8);
        hd.va = va; hd.ret = ret; hd.npages = (uint32_t)np; hd.page = PAGE; hd.seq = seq;
        cpu_save(&hd.in);
        for (size_t p = 0; p < np; p++) {
            hb[p] = page_hash(page_ptr(p));
            store_page(hb[p], page_ptr(p));
        }
        fflush(s_idx);
        pthread_mutex_unlock(&s_cap_mu);
        lifted();
        cpu_save(&hd.out);
        for (size_t p = 0; p < np; p++)
            hb[np + p] = page_hash(page_ptr(p));
        {
            char path[700], dir[640];
            FILE *f;
            snprintf(dir, sizeof dir, "%s/cases/%08X", s_dir, va);
            mkdir(dir, 0755);
            snprintf(path, sizeof path, "%s/%llu.case", dir, (unsigned long long)seq);
            pthread_mutex_lock(&s_cap_mu);
            if ((f = fopen(path, "wb"))) {
                fwrite(&hd, sizeof hd, 1, f);
                fwrite(hb, sizeof *hb, np * 2, f);
                fclose(f);
                s_cap_taken[i]++;
            }
        }
        free(hb);
    }
    if (s_cap_taken[i] == 1 || s_cap_taken[i] == s_cap_budget)
        fprintf(stderr, "[REPLAY] captured %s 0x%08X: %d of %d calls (call #%llu)\n",
                name, va, s_cap_taken[i], s_cap_budget, (unsigned long long)seq);
    pthread_mutex_unlock(&s_cap_mu);
}

/* ================================================================ replay */

typedef struct {
    int status;                 /* 0 ran, 1 crashed, 2 hung, 3 could not load */
    int sig;
    CpuState out;
} RunResult;

static uint8_t *s_ram_a, *s_ram_b;      /* shared with the children: RAM after a run */
static RunResult *s_res;                /* shared: one result */

enum { RUN_LIFTED, RUN_GLUE, RUN_BREAK };

/* The byte the negative control flips for a void routine, found from the entry
 * state (undeclared_writes): the first declared range, else the first word the
 * original changes. 0: nothing to flip (blind). Not from inside the child: by
 * then the routine has overwritten what writes() reads (its argument slots). */
static uint32_t s_flip_va;

static void corrupt(const ReadableRoutine *rt, const CpuState *in, uint8_t *ram)
{
    /* As DAH_READABLE_BREAK: flip the result; for a void routine, one byte the
     * routine writes. */
    (void)in; (void)ram;
    if (rt->ret == RET_INT || rt->ret == RET_AL) { g_eax ^= 1u; return; }
    if (rt->ret == RET_ST0) {
        uint64_t bits;
        memcpy(&bits, &g_fp_stack[g_fp_top & 7], 8);
        bits ^= 1u;
        memcpy(&g_fp_stack[g_fp_top & 7], &bits, 8);
        return;
    }
    if (!s_flip_va) { s_res->sig = -1; return; }   /* "nothing to flip": a blind control */
    GUEST(uint8_t, s_flip_va)[0] ^= 1u;
    s_res->sig = 0;
}

/* Load the case's RAM, run one version in a child, leave RAM-after in `out`. */
static int run_case(const ReadableRoutine *rt, const CaseHdr *hd, const uint64_t *before,
                    int what, uint8_t *out, RunResult *res)
{
    size_t np = hd->npages;
    pid_t pid;
    int st;

    for (size_t p = 0; p < np; p++)
        if (!load_page(before[p], page_ptr(p))) { res->status = 3; return 0; }
    memset(s_res, 0, sizeof *s_res);
    pid = fork();
    if (pid == 0) {
        alarm(10);
        cpu_load(&hd->in);
        if (what == RUN_LIFTED) rt->lifted();
        else rt->glue();
        if (what == RUN_BREAK) corrupt(rt, &hd->in, out);
        cpu_save(&s_res->out);
        for (size_t p = 0; p < np; p++)
            memcpy(out + p * PAGE, page_ptr(p), PAGE);
        _exit(0);
    }
    if (pid < 0 || waitpid(pid, &st, 0) < 0) { res->status = 1; return 0; }
    *res = *s_res;
    if (WIFSIGNALED(st)) {
        res->status = WTERMSIG(st) == SIGALRM ? 2 : 1;
        res->sig = WTERMSIG(st);
        return 0;
    }
    res->status = 0;
    return 1;
}

/* What the live shadow cannot see. It restores and compares only the declared
 * ranges and the caller's argument area, so a word the original changes anywhere
 * else (a callee's global, the middle of a partly declared array) is neither
 * checked nor restored, and the readable run then starts from memory the original
 * already changed: replay passes, live fails. Called in the parent, whose guest
 * memory is the case's entry state; `after` is the lifted run's. Returns the number
 * of changed words outside, the first in *at; -1 when writes() overflowed. */
static int undeclared_writes(const ReadableRoutine *rt, const CaseHdr *hd, const uint64_t *before,
                             const uint8_t *after, size_t np, uint32_t *at)
{
    GuestRange r[READABLE_MAX_RANGES];
    CpuState now;
    int n = 0, words = 0;
    uint32_t args_lo = hd->in.esp, args_hi = hd->in.esp + 4u + 0x40u;
    static uint8_t entry[PAGE];
    uint32_t first_changed = 0;

    s_flip_va = 0;

    /* Guest memory is a shared mapping (the RAM mirrors alias it), so a child's
     * writes show in the parent: restore the entry state before asking writes(). */
    for (size_t p = 0; p < np; p++)
        if (page_hash(page_ptr(p)) != before[p] && !load_page(before[p], page_ptr(p)))
            return 0;
    if (rt->writes) {
        cpu_save(&now);
        cpu_load(&hd->in);
        n = rt->writes(r, READABLE_MAX_RANGES);
        cpu_load(&now);
        if (n >= 0 && guest_ranges_bytes(r, n) > READABLE_SNAP_BYTES)
            n = -1;                       /* live shadow would refuse it too */
        s_flip_va = n > 0 && r[0].len ? r[0].va : 0;
        if (n < 0) { n = 0; words = -1; }
        for (int k = 0; k < n; k++)       /* the routine's own locals: dead on return, never compared */
            if (r[k].len && r[k].va < hd->in.esp && r[k].va + FRAME_WINDOW >= hd->in.esp) {
                *at = r[k].va;
                return -2;
            }
    }
    for (size_t p = 0; p < np; p++) {
        if (page_ignored(p) || page_hash(after + p * PAGE) == before[p]) continue;
        memcpy(entry, page_ptr(p), PAGE);
        for (uint32_t o = 0; o < PAGE; o += 4) {
            uint32_t va = page_va(p) + o, u, v;
            memcpy(&u, entry + o, 4);
            memcpy(&v, after + p * PAGE + o, 4);
            if (u == v) continue;
            if (va < args_hi && va + FRAME_WINDOW >= args_lo) continue;   /* frame and argument area */
            if (!first_changed) first_changed = va;
            if (words < 0) continue;                    /* writes() overflowed: count nothing */
            int in = 0;
            for (int k = 0; k < n && !in; k++)
                in = va + 4u > r[k].va && va < r[k].va + r[k].len;
            if (!in && !words++) *at = va;
            if (!in && getenv("DAH_REPLAY_DIFFDUMP"))
                fprintf(stderr, "[REPLAY]   undeclared %08X: %08X -> %08X\n", va, u, v);
        }
    }
    if (!s_flip_va) s_flip_va = first_changed;
    return words;
}

/* The caller's argument area, compared as the live shadow compares it (64 bytes
 * from entry esp + 4) even when the routine popped it: below the final esp, but
 * not the routine's own frame. Set per case. */
static uint32_t s_args_lo, s_args_hi;
static int s_diffdump = -1;

/* Lifted vs other: "" when equal, else what differs (and where, for memory). */
static const char *compare(const ReadableRoutine *rt, const RunResult *a, const uint8_t *ma,
                           const RunResult *b, const uint8_t *mb, size_t size,
                           uint32_t *at, uint32_t *x, uint32_t *y, int *nwords)
{
    const CpuState *p = &a->out, *q = &b->out;
    *nwords = 0;
    if (s_diffdump < 0)
        s_diffdump = getenv("DAH_REPLAY_DIFFDUMP") != NULL;
    if (p->esp != q->esp) return "esp";
    if (p->ebx != q->ebx || p->esi != q->esi || p->edi != q->edi || p->ebp != q->ebp)
        return "callee-saved registers";
    if (rt->ret == RET_INT && p->eax != q->eax) return "eax";
    if (rt->ret == RET_AL && (p->eax & 0xFF) != (q->eax & 0xFF)) return "al";
    if (rt->ret == RET_ST0 && (p->fp_top != q->fp_top
        || memcmp(&p->fp[p->fp_top & 7], &q->fp[q->fp_top & 7], 8)))
        return "ST0";
    size_t lo = p->esp > FRAME_WINDOW ? p->esp - FRAME_WINDOW : 0, hi = p->esp;
    for (size_t pg = 0; pg * PAGE < size; pg++) {
        if (page_ignored(pg) || !memcmp(ma + pg * PAGE, mb + pg * PAGE, PAGE)) continue;
        for (size_t o = pg * PAGE; o < (pg + 1) * PAGE; o += 4) {
            uint32_t va = page_va(pg) + (uint32_t)(o - pg * PAGE);
            if (va >= lo && va < hi && !(va >= s_args_lo && va < s_args_hi))
                continue;                               /* the callee's frame */
            uint32_t u, v;
            memcpy(&u, ma + o, 4); memcpy(&v, mb + o, 4);
            if (u != v) {
                if (!*nwords) { *at = va; *x = u; *y = v; }
                if (s_diffdump && *nwords < 48)
                    fprintf(stderr, "[DIFF] %08X lifted %08X readable %08X\n", va, u, v);
                (*nwords)++;
            }
        }
    }
    return *nwords ? "memory" : "";
}

int dah_readable_replay_main(void)
{
    size_t np = all_pages(), size = np * PAGE;
    uint8_t *ram_l2;
    int n = dah_readable_routine_count(), all_pass = 1, asked = 0;
    uint64_t *hashes = malloc(np * 2 * sizeof *hashes);

    if (!store_open(0)) return 2;
    s_ram_a = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    s_ram_b = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    ram_l2 = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    s_res = mmap(NULL, sizeof *s_res, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (s_ram_a == MAP_FAILED || s_ram_b == MAP_FAILED || ram_l2 == MAP_FAILED || s_res == MAP_FAILED) {
        fprintf(stderr, "Warning: [REPLAY] cannot map %zu MB buffers\n", size >> 20);
        return 2;
    }
    fprintf(stderr, "[REPLAY] replay from %s: %zu pages stored\n", s_dir, s_tab_n);

    for (int i = 0; i < n; i++) {
        const ReadableRoutine *rt = dah_readable_routine_at(i);
        char dir[640], path[900];
        int cases = 0, usable = 0, pass = 0, mism = 0, unf = 0, nondet = 0, crash = 0;
        int brk = 0, brk_blind = 0, shown = 0, undecl = 0, overflow = 0;
        time_t t0 = time(NULL);
        if (!dah_readable_enabled(i)) continue;
        snprintf(dir, sizeof dir, "%s/cases/%08X", s_dir, rt->va);
        for (uint64_t seq = 1; seq;
             seq = (seq < 16u) ? seq * 2u : (seq < 256u ? seq + 1u : seq * 2u)) {
            CaseHdr hd;
            RunResult a, a2, r, bk;
            FILE *f;
            uint32_t at = 0, x = 0, y = 0;
            int nw;
            const char *why;

            snprintf(path, sizeof path, "%s/%llu.case", dir, (unsigned long long)seq);
            if (!(f = fopen(path, "rb"))) { if (seq > (1ull << 40)) break; continue; }
            if (fread(&hd, sizeof hd, 1, f) != 1 || memcmp(hd.magic, CASE_MAGIC, 8)
                || hd.npages != np || hd.va != rt->va
                || fread(hashes, sizeof *hashes, np * 2, f) != np * 2) {
                fclose(f);
                fprintf(stderr, "Warning: [REPLAY] %s: not a case for this build\n", path);
                continue;
            }
            fclose(f);
            cases++;
            s_args_lo = hd.in.esp + 4u;
            s_args_hi = hd.in.esp + 4u + 0x40u;
            if (!run_case(rt, &hd, hashes, RUN_LIFTED, s_ram_a, &a)) {
                crash++;
                if (shown++ < 3)
                    fprintf(stderr, "[REPLAY]   call #%llu: the lifted code %s in replay (signal %d)\n",
                            (unsigned long long)seq, a.status == 2 ? "hung" : a.status == 3 ? "could not load" : "crashed", a.sig);
                continue;
            }
            /* faithful: the replay did what the live call did */
            {
                char why[160] = "";
                if (a.out.esp != hd.out.esp || a.out.ebx != hd.out.ebx || a.out.esi != hd.out.esi
                    || a.out.edi != hd.out.edi || a.out.ebp != hd.out.ebp)
                    snprintf(why, sizeof why, "registers (esp %08X live %08X)", a.out.esp, hd.out.esp);
                else if ((rt->ret == RET_INT && a.out.eax != hd.out.eax)
                         || (rt->ret == RET_AL && (a.out.eax & 0xFF) != (hd.out.eax & 0xFF)))
                    snprintf(why, sizeof why, "eax %08X, live %08X", a.out.eax, hd.out.eax);
                else if (rt->ret == RET_ST0 && (a.out.fp_top != hd.out.fp_top
                         || memcmp(&a.out.fp[a.out.fp_top & 7], &hd.out.fp[hd.out.fp_top & 7], 8)))
                    snprintf(why, sizeof why, "ST0 %.9g, live %.9g",
                             a.out.fp[a.out.fp_top & 7], hd.out.fp[hd.out.fp_top & 7]);
                size_t lo = a.out.esp > FRAME_WINDOW ? a.out.esp - FRAME_WINDOW : 0;
                for (size_t p = 0; p < np && !why[0]; p++) {
                    if (page_ignored(p)) continue;
                    if (page_va(p) + PAGE > lo && page_va(p) < a.out.esp) continue;   /* frame */
                    uint64_t h = page_hash(s_ram_a + p * PAGE);
                    /* the pages the replay wrote must match the live call's */
                    if (h != hashes[p] && h != hashes[np + p])
                        snprintf(why, sizeof why, "page %08X (before %016llX live-after %016llX replay %016llX)",
                                 page_va(p), (unsigned long long)hashes[p],
                                 (unsigned long long)hashes[np + p], (unsigned long long)h);
                }
                if (why[0]) {
                    unf++;
                    if (shown++ < 3)
                        fprintf(stderr, "[REPLAY]   call #%llu: unfaithful - the lifted code in replay "
                                "does not do what it did live: %s\n", (unsigned long long)seq, why);
                    continue;
                }
            }
            /* deterministic: lifted twice gives one answer */
            run_case(rt, &hd, hashes, RUN_LIFTED, ram_l2, &a2);
            if (a2.status || *compare(rt, &a, s_ram_a, &a2, ram_l2, size, &at, &x, &y, &nw)) {
                nondet++;
                continue;
            }
            usable++;
            {
                uint32_t where = 0;
                int w = undeclared_writes(rt, &hd, hashes, s_ram_a, np, &where);
                if (w == -2 && undecl++ < 3)
                    fprintf(stderr, "[REPLAY]   call #%llu: a declared range at %08X is below the "
                            "stack pointer, in the routine's own frame: declare only memory that "
                            "outlives the call\n", (unsigned long long)seq, where);
                if (w == -1) overflow++;
                else if (w > 0 && undecl++ < 3)
                    fprintf(stderr, "[REPLAY]   call #%llu: the original changes %d words outside the "
                            "declared ranges, first at %08X: the live check cannot see them\n",
                            (unsigned long long)seq, w, where);
            }
            if (!run_case(rt, &hd, hashes, RUN_GLUE, s_ram_b, &r)) {
                mism++;
                if (shown++ < 3)
                    fprintf(stderr, "[REPLAY]   call #%llu: the readable version %s (signal %d)\n",
                            (unsigned long long)seq, r.status == 2 ? "hung" : "crashed", r.sig);
                continue;
            }
            why = compare(rt, &a, s_ram_a, &r, s_ram_b, size, &at, &x, &y, &nw);
            if (*why) {
                mism++;
                if (shown++ < 3) {
                    /* the children's writes show here (shared mapping): the entry stack first */
                    for (size_t p = 0; p < np; p++)
                        if (page_va(p) == ((hd.in.esp + 4u) & ~(PAGE - 1u)) || page_va(p) == ((hd.in.esp + 20u) & ~(PAGE - 1u)))
                            load_page(hashes[p], page_ptr(p));
                    fprintf(stderr, "[REPLAY]   call #%llu MISMATCH in %s. entry eax=%08X ecx=%08X edx=%08X "
                            "esp=%08X args %08X %08X %08X %08X\n", (unsigned long long)seq, why,
                            hd.in.eax, hd.in.ecx, hd.in.edx, hd.in.esp,
                            GUEST_U32(hd.in.esp + 4), GUEST_U32(hd.in.esp + 8),
                            GUEST_U32(hd.in.esp + 12), GUEST_U32(hd.in.esp + 16));
                    fprintf(stderr, "[REPLAY]     lifted eax=%08X esp=%08X st0=%.9g | readable eax=%08X esp=%08X st0=%.9g\n",
                            a.out.eax, a.out.esp, a.out.fp[a.out.fp_top & 7],
                            r.out.eax, r.out.esp, r.out.fp[r.out.fp_top & 7]);
                    if (!strcmp(why, "memory"))
                        fprintf(stderr, "[REPLAY]     %d words differ; first at %08X: lifted %08X readable %08X\n",
                                nw, at, x, y);
                }
                continue;
            }
            pass++;
            run_case(rt, &hd, hashes, RUN_BREAK, s_ram_b, &bk);
            if (bk.sig == -1) brk_blind++;
            else if (bk.status || *compare(rt, &a, s_ram_a, &bk, s_ram_b, size, &at, &x, &y, &nw)) brk++;
        }
        asked++;
        {
            const char *v = !cases ? "NO-CASES"
                          : mism ? "FAIL"
                          : undecl ? "UNDECLARED"
                          : !usable ? "NOT-REPLAYABLE"
                          : brk_blind ? "BLIND"
                          : brk != pass ? "BLIND"
                          : usable * 2 < cases ? "PASS-THIN" : "PASS";
            fprintf(stderr, "[REPLAY] 0x%08X %s cases=%d usable=%d pass=%d mismatch=%d unfaithful=%d "
                    "nondet=%d crash=%d break=%d/%d undeclared=%d too-big=%d%s %lds VERDICT=%s\n",
                    rt->va, rt->name, cases, usable, pass, mism, unf, nondet, crash, brk, pass,
                    undecl, overflow,
                    brk_blind ? " (void routine with no write range: the control cannot fire)" : "",
                    (long)(time(NULL) - t0), v);
            if (overflow * 10 > usable)
                fprintf(stderr, "Warning: [REPLAY] 0x%08X %s: writes() overflowed on %d of %d recorded calls; "
                        "the live check skips such calls and fails past 1 in 10\n", rt->va, rt->name, overflow, usable);
            if (strcmp(v, "PASS")) all_pass = 0;
        }
    }
    if (!asked) {
        fprintf(stderr, "Warning: [REPLAY] no routine enabled (DAH_READABLE_ONLY names none registered?)\n");
        return 2;
    }
    return all_pass ? 0 : 1;
}
#endif
