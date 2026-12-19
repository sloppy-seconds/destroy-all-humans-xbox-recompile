/*
 * The fast Fourier transform's closing pass (x87, single precision).
 *
 * After the half-length complex transform of a real signal the spectrum is still
 * mixed with its mirror image; this pass separates them, one twiddle pair at a
 * time, from both ends of the array towards the middle.
 */
#include "readable.h"
#include <stdbool.h>

#define HALF_VA 0x00225C3Cu      /* the float constant the twiddle is subtracted from */

/* 0x0017F670: the separating pass. d = the data (n floats, pairs of real and
 * imaginary), tw = the twiddle table, m = its stride. With half = n / 2 (signed)
 * and q = 2m / half, pass t = 0, 1, ... (while the front index 2 + 2t stays below
 * half; none when half <= 2) works on the front pair (d[lo], d[lo+1]) and the mirror
 * pair (d[hi], d[hi+1]), lo = 2 + 2t, hi = n - 2 - 2t:
 *   a = 1/2 - tw[m - q (t+1)]      b = tw[q (t+1)]
 *   x = d[lo] - d[hi]              y = d[lo+1] + d[hi+1]
 *   u = x a - y b                  v = x b + y a        (x87, rounded each step)
 *   d[lo] -= u   d[lo+1] -= v   d[hi] += u   d[hi+1] -= v
 * Each store reads its old value afresh, so overlapping pairs come out as the
 * original's. Returns whether any pass ran; the last u (as stored) and q go back
 * through the out parameters. */
static bool fft_split_pass(float *d, int32_t n, const float *tw, int32_t m, float *last_u, int32_t *q_out)
{
    int32_t half = n >> 1, q = (2 * m) / half, lo = 2, hi = n - 2, t = 0;
    float half_const = *GUEST(const float, HALF_VA);

    *q_out = q;
    if (half <= lo)
        return false;
    do {
        t++;
        double a = x87_sub(half_const, tw[m - q * t]);
        double b = tw[q * t];
        double x = x87_sub(d[lo], d[hi]);
        double y = x87_add(d[lo + 1], d[hi + 1]);
        float u = (float)x87_sub(x87_mul(x, a), x87_mul(y, b));
        double v = x87_add(x87_mul(x, b), x87_mul(y, a));
        d[lo] = (float)x87_sub(d[lo], u);
        d[lo + 1] = (float)x87_sub(d[lo + 1], v);
        d[hi] = (float)x87_add(u, d[hi]);
        d[hi + 1] = (float)x87_sub(d[hi + 1], v);
        *last_u = u;
        lo += 2;
        hi -= 2;
    } while (lo < half);
    return true;
}

/* eax = the twiddle table, esi = the data; arguments n and m. The original keeps
 * its loop variables in the argument slots: n's slot ends holding the last u, m's
 * slot -4q (kept). */
void fft_glue_split_pass(void)
{
    uint32_t n_slot = g_esp + 4u, m_slot = g_esp + 8u;
    float last_u = 0.0f;
    int32_t q;
    int32_t m = (int32_t)GUEST_U32(m_slot);
    if (fft_split_pass(GUEST(float, g_esi), (int32_t)GUEST_U32(n_slot), GUEST(const float, g_eax), m, &last_u, &q)) {
        *GUEST(float, n_slot) = last_u;
        GUEST_U32(m_slot) = (uint32_t)(-4 * q);
    }
    guest_return(0);
}

/* Every pair a pass touches: the front from d[2] and the mirror from the end,
 * 8 bytes a pass each side (a call with no pass still declares the first two
 * pairs, so the negative control has a byte to flip), and the two argument slots. */
int fft_writes_split_pass(GuestRange *out, int max)
{
    int32_t n = (int32_t)guest_arg(0), half = n >> 1, passes = half > 2 ? (half - 1) / 2 : 1;
    uint32_t side = 8u * (uint32_t)(passes > 2 ? passes : 2);
    int count = add_write_range(out, max, 0, g_esp + 4u, 8);
    count = add_write_range(out, max, count, g_esi + 8u, side);
    if (half > 2)
        count = add_write_range(out, max, count, g_esi + 4u * (uint32_t)n - side, side);
    return count;
}
