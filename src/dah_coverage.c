/* DAH_COVERAGE=<file>: which guest routines a run actually calls, and how often.
 *
 * Every direct and indirect call passes recomp_lookup_manual(), so counting
 * there covers both without regenerating the code with trace hooks. The file is
 * rewritten every 10 s and at exit as "VA<TAB>calls" lines (a killed run keeps
 * its last dump). tools/routine_status.py --coverage reads it, so the routine
 * checklist can say which routines a given route exercises -- a routine the
 * route never calls cannot be shadow-verified by that route.
 *
 * The entry point of the run (called by the startup code, not through the
 * lookup) and routines reached only by fallthrough are not seen.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define COV_SLOTS 32768u                  /* power of two; ~12.7k routines exist */

static struct { uint32_t va; uint64_t calls; } s_cov[COV_SLOTS];
static const char *s_path;
static int s_on = -1;

static void cov_dump(void)
{
    char tmp[1024];
    FILE *f;
    snprintf(tmp, sizeof tmp, "%s.tmp", s_path);
    f = fopen(tmp, "w");
    if (!f)
        return;
    for (uint32_t i = 0; i < COV_SLOTS; i++) {
        uint32_t va = __atomic_load_n(&s_cov[i].va, __ATOMIC_RELAXED);
        if (va)
            fprintf(f, "%08X\t%llu\n", va,
                    (unsigned long long)__atomic_load_n(&s_cov[i].calls, __ATOMIC_RELAXED));
    }
    fclose(f);
    rename(tmp, s_path);
}

void dah_coverage_hit(uint32_t va)
{
    if (s_on <= 0) {
        if (s_on == 0)
            return;
        s_path = getenv("DAH_COVERAGE");     /* first call: boot thread */
        s_on = s_path && *s_path;
        if (!s_on)
            return;
        fprintf(stderr, "[COVERAGE] counting routine calls into %s\n", s_path);
        atexit(cov_dump);
    }
    uint32_t i = (va * 2654435761u) & (COV_SLOTS - 1);
    for (uint32_t n = 0; n < COV_SLOTS; n++, i = (i + 1) & (COV_SLOTS - 1)) {
        uint32_t cur = __atomic_load_n(&s_cov[i].va, __ATOMIC_ACQUIRE);
        if (cur == 0) {
            uint32_t expect = 0;
            if (!__atomic_compare_exchange_n(&s_cov[i].va, &expect, va, 0,
                                             __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
                cur = expect;               /* another thread took the slot */
            else
                cur = va;
        }
        if (cur == va) {
            __atomic_fetch_add(&s_cov[i].calls, 1, __ATOMIC_RELAXED);
            break;
        }
    }
    {
        static time_t last;
        time_t now = time(NULL);
        if (now - __atomic_load_n(&last, __ATOMIC_RELAXED) >= 10) {
            __atomic_store_n(&last, now, __ATOMIC_RELAXED);
            cov_dump();
        }
    }
}
