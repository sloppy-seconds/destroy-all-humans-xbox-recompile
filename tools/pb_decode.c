/* pb_decode.c -- independent NV2A pushbuffer framer, for diffing against the
 * emulator's own scanner.
 *
 * Why this exists: every in-band attempt to locate the emulator's pushbuffer
 * desync graded the scanner's parse using the scanner's parse, so none of them
 * could show that the parse itself was wrong. This file frames the same bytes
 * with rules transcribed from xemu's pusher (references/xemu-src/hw/xbox/nv2a/
 * pfifo.c, nv2a_push_buffer) and nothing else, so a disagreement is evidence
 * about the scanner rather than restatement of it.
 *
 * The framing rules, in xemu's order of precedence -- and note they are tested
 * ONLY when no method is mid-parameters, which a naive scanner gets wrong:
 *
 *   (w & 3) == 3                       CALL   target = (w & 0x1ffffffc) | 0x80000000
 *   (w & 3) == 1                       JUMP   target = (w & 0x1ffffffc) | 0x80000000
 *   (w & 0xe0000003) == 0x20000000     old-style JUMP, target = w & 0x1ffffffc
 *   (w & 0xe0030003) == 0x00000000     INC    header, count = (w>>18)&0x7ff
 *   (w & 0xe0030003) == 0x40000000     NONINC header
 *   w == 0x00020000                    RETURN
 *   anything else                      framing error
 *
 * Build:  cc -O2 -o pb_decode pb_decode.c
 * Use:    ./pb_decode ring.bin > ref.txt
 *         diff <(sort ref.txt) <(sort hdrlog.txt)
 *
 * Input format: uint32 lo, uint32 hi, then (hi-lo) bytes of ring.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define RAM_BYTES (256u * 1024u * 1024u)

static uint32_t rd(const uint8_t *p, uint32_t off)
{
    uint32_t v;
    __builtin_memcpy(&v, p + off, 4);
    return v;
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "ring.bin", "rb");
    uint32_t lo, hi, n, i, start = 0;
    uint8_t *buf;
    unsigned long headers = 0, data = 0, errs = 0, flows = 0;

    if (!f) { fprintf(stderr, "cannot open ring dump\n"); return 1; }
    if (fread(&lo, 4, 1, f) != 1 || fread(&hi, 4, 1, f) != 1) {
        fprintf(stderr, "short header\n"); return 1;
    }
    /* A linear sweep from an arbitrary offset cannot self-synchronise -- the
     * ring has no phase marker, which is the whole difficulty here. It needs a
     * real command boundary to start from. The title supplies one: it emits a
     * JUMP to 0x012ED000 every lap, and hardware lands where a jump points, so
     * that address is a boundary by construction rather than by guess. */
    if (argc > 2) {
        start = (uint32_t)strtoul(argv[2], NULL, 16);
        if (start < lo || start >= hi) {
            fprintf(stderr, "start outside span\n"); return 1;
        }
    }
    n = hi - lo;
    buf = malloc(n);
    if (!buf) { fprintf(stderr, "out of memory\n"); return 1; }
    /* The emulator rewrites this file periodically, so a read can land on a
     * partially written copy. Take what is there and shrink the span to match
     * rather than failing -- the sweep only needs a valid prefix. */
    n = (uint32_t)fread(buf, 1, n, f);
    n &= ~3u;
    hi = lo + n;
    fclose(f);

    /* Linear sweep, xemu framing, method_count gating every classification
     * test. No PUT, no resync policy: the point is framing alone. */
    for (i = start - lo; i + 4 <= n; i += 4) {
        uint32_t w = rd(buf, i);
        uint32_t count, method;

        if (w == 0u)
            continue;                       /* ring slack between batches */

        if ((w & 3u) == 3u || (w & 3u) == 1u) {
            flows++;
            printf("%08X FLOW %08X\n", lo + i, (w & 0x1ffffffcu) | 0x80000000u);
            continue;
        }
        if ((w & 0xe0000003u) == 0x20000000u) {
            flows++;
            printf("%08X FLOW %08X\n", lo + i, w & 0x1ffffffcu);
            continue;
        }
        if ((w & 0xe0030003u) == 0x00000000u || (w & 0xe0030003u) == 0x40000000u) {
            count  = (w >> 18) & 0x7ffu;
            method = w & 0x1ffcu;
            headers++;
            /* Print the first parameter too. Whether a method's parameters are
             * plausible is a question the domain can answer -- a DMA handle
             * past the end of RAMIN is impossible whatever the framing -- so
             * this is evidence about the stream rather than about a decoder. */
            if (count >= 1u && i + 8u <= n)
                printf("%08X %04X %u %08X\n", lo + i, method, count,
                       rd(buf, i + 4u));
            else
                printf("%08X %04X %u -\n", lo + i, method, count);
            /* Consume the parameters so the next word is classified as a
             * command, exactly as the hardware's method_count gate does. */
            if (i + (count + 1u) * 4u > n)
                break;
            /* Expand the run. An INC header at method M with count N dispatches
             * M, M+4, ... M+4N, one parameter each; NONINC sends every parameter
             * to M. Without this expansion the tool only ever reports header
             * methods, so a method reached mid-run -- which is where most NV2A
             * methods actually arrive from -- is invisible to it, and a
             * comparison against a scanner that does expand runs is meaningless. */
            {
                uint32_t j;
                int noninc = (w & 0xe0030003u) == 0x40000000u;

                for (j = 0; j < count; j++)
                    printf("%08X RUN %04X %08X\n", lo + i,
                           noninc ? method : (method + 4u * j) & 0x1FFCu,
                           rd(buf, i + 4u + 4u * j));
            }
            i += count * 4u;
            data += count;
            continue;
        }
        if (w == 0x00020000u) {
            flows++;
            printf("%08X RETURN\n", lo + i);
            continue;
        }
        errs++;
        if (errs <= 20)
            printf("%08X ERR %08X\n", lo + i, w);
    }

    fprintf(stderr, "span 0x%08X..0x%08X (%u bytes): %lu headers, %lu params, "
                    "%lu flows, %lu framing errors\n",
            lo, hi, n, headers, data, flows, errs);
    return 0;
}
