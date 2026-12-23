/* DAH_ROUTE=<file>: scripted pad input timed by the title's own frame counter.
 *
 * Same route format as tools/xemu_lab.py (the xemu side of a comparison), so
 * one file drives both and the steps land on the same frame-counter values:
 *     <loops> <buttons> [lx ly rx ry]      # comment
 * buttons: '-' or '+'-joined START BACK A B X Y BLACK WHITE LT RT UP DOWN LEFT
 * RIGHT LS RS. Loop 0 is the counter at the first XInputGetState call. After
 * the last step the pad stays neutral.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern uintptr_t g_xbox_mem_offset;

/* src/dah_scene_trace.c; a no-op unless DAH_SCENE_TRACE is set. */
void dah_scene_trace_route(int step, uint32_t start_loop, uint32_t rel,
                           uint16_t buttons, const int16_t sticks[4]);

#define LOOP_COUNTER_VA 0x0025B1DCu
#define MAX_STEPS 4096

typedef struct {
    uint32_t loops;
    uint16_t buttons;
    uint8_t analog[8];
    int16_t sticks[4];
} RouteStep;

static RouteStep steps[MAX_STEPS];
static int step_count = -1;          /* -1: not loaded yet; 0: no route */
static int have_origin;
static uint32_t origin;

static int parse_button(const char *name, RouteStep *st)
{
    static const struct { const char *n; uint16_t digital; int analog; } map[] = {
        {"UP", 0x0001, -1}, {"DOWN", 0x0002, -1}, {"LEFT", 0x0004, -1},
        {"RIGHT", 0x0008, -1}, {"START", 0x0010, -1}, {"BACK", 0x0020, -1},
        {"LS", 0x0040, -1}, {"RS", 0x0080, -1},
        {"A", 0, 0}, {"B", 0, 1}, {"X", 0, 2}, {"Y", 0, 3},
        {"BLACK", 0, 4}, {"WHITE", 0, 5}, {"LT", 0, 6}, {"RT", 0, 7},
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++) {
        if (strcasecmp(name, map[i].n) != 0)
            continue;
        if (map[i].analog >= 0)
            st->analog[map[i].analog] = 255;
        else
            st->buttons |= map[i].digital;
        return 1;
    }
    return 0;
}

static void load_route(void)
{
    const char *path = getenv("DAH_ROUTE");
    char line[256];
    FILE *f;

    step_count = 0;
    if (!path || !*path)
        return;
    f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "Warning: DAH_ROUTE: cannot open %s\n", path);
        return;
    }
    while (step_count < MAX_STEPS && fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#'), *tok, *save;
        RouteStep st;
        memset(&st, 0, sizeof st);
        if (hash)
            *hash = 0;
        tok = strtok_r(line, " \t\r\n", &save);
        if (!tok)
            continue;
        st.loops = (uint32_t)strtoul(tok, NULL, 0);
        tok = strtok_r(NULL, " \t\r\n", &save);
        if (tok && strcmp(tok, "-") != 0) {
            char *b, *bsave;
            for (b = strtok_r(tok, "+", &bsave); b; b = strtok_r(NULL, "+", &bsave))
                if (!parse_button(b, &st))
                    fprintf(stderr, "Warning: DAH_ROUTE: unknown button '%s'\n", b);
        }
        for (int i = 0; i < 4 && (tok = strtok_r(NULL, " \t\r\n", &save)); i++)
            st.sticks[i] = (int16_t)strtol(tok, NULL, 0);
        steps[step_count++] = st;
    }
    fclose(f);
    fprintf(stderr, "[ROUTE] %s: %d steps, timed by the frame counter\n", path, step_count);
}

/* ---- recording: the inverse of the replay path --------------------------
 *
 * DAH_ROUTE_RECORD=<path> writes what the live pad did back out as a route file, so a
 * human session can be replayed deterministically and lined up against a trace. A route
 * file is the only way to know what the stick was doing at a given clip: watching the
 * game gives pairs and timings but no input, and the input is the label. Runs of
 * identical polls collapse into one line, so the file stays replayable by load_route().
 */
static FILE *rec_out;
static RouteStep rec_cur;
static uint32_t rec_loops;
static int rec_inited;
static int rec_started;

static void rec_flush(void)
{
    static const struct { uint16_t d; const char *n; } dig[] = {
        { 0x0001, "UP" }, { 0x0002, "DOWN" }, { 0x0004, "LEFT" }, { 0x0008, "RIGHT" },
        { 0x0010, "START" }, { 0x0020, "BACK" }, { 0x0040, "LS" }, { 0x0080, "RS" },
    };
    static const struct { int a; const char *n; } ana[] = {
        { 0, "A" }, { 1, "B" }, { 2, "X" }, { 3, "Y" },
        { 4, "BLACK" }, { 5, "WHITE" }, { 6, "LT" }, { 7, "RT" },
    };
    char b[128];
    size_t n = 0;

    if (!rec_out || rec_loops == 0)
        return;
    for (size_t i = 0; i < sizeof dig / sizeof dig[0]; i++)
        if (rec_cur.buttons & dig[i].d)
            n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", n ? "+" : "", dig[i].n);
    for (size_t i = 0; i < sizeof ana / sizeof ana[0]; i++)
        if (rec_cur.analog[ana[i].a])
            n += (size_t)snprintf(b + n, sizeof b - n, "%s%s", n ? "+" : "", ana[i].n);
    if (n == 0)
        snprintf(b, sizeof b, "-");
    fprintf(rec_out, "%u %s %d %d %d %d\n", rec_loops, b,
            rec_cur.sticks[0], rec_cur.sticks[1], rec_cur.sticks[2], rec_cur.sticks[3]);
    fflush(rec_out);
    memset(&rec_cur, 0, sizeof rec_cur);
    rec_loops = 0;
}

void dah_route_record(uint16_t buttons, const uint8_t analog[8], const int16_t sticks[4])
{
    RouteStep st;

    if (!rec_inited) {
        const char *p;
        rec_inited = 1;
        p = getenv("DAH_ROUTE_RECORD");
        if (p && *p) {
            rec_out = fopen(p, "w");
            if (!rec_out)
                fprintf(stderr, "Warning: DAH_ROUTE_RECORD: cannot open %s\n", p);
            else
                atexit(rec_flush);
        }
    }
    if (!rec_out)
        return;
    if (!rec_started) {
        rec_started = 1;
        fprintf(stderr, "[ROUTE-REC] recording live input to %s\n",
                getenv("DAH_ROUTE_RECORD"));
        fflush(stderr);
    }
    memset(&st, 0, sizeof st);
    st.buttons = buttons;
    for (int i = 0; i < 8; i++)
        st.analog[i] = analog[i] < 8 ? 0 : analog[i];
    /* A resting stick jitters by tens of units, which would make every poll a "change"
     * and blow past the replay step cap with noise. Deadzone, then quantise. */
    for (int i = 0; i < 4; i++) {
        int v = sticks[i];
        if (v > -800 && v < 800)
            v = 0;
        else
            v = ((v < 0 ? -v : v) + 128) / 256 * 256 * (v < 0 ? -1 : 1);
        st.sticks[i] = (int16_t)v;
    }
    if (st.buttons != rec_cur.buttons || memcmp(st.analog, rec_cur.analog, 8) != 0
        || memcmp(st.sticks, rec_cur.sticks, 8) != 0) {
        rec_flush();
        rec_cur = st;
    }
    rec_loops++;
    /* A run only ends when the input changes, and a session can be killed mid-run by
     * timeout(1) - SIGTERM skips atexit, so the last run would be lost. Bound it. */
    if (rec_loops >= 240)
        rec_flush();
}

/* DAH_POSLOG=1: at each new frame-counter loop, Crypto's position as
 * "[POS] loop <n> <x> <y> <z>", printed when it changed. The chain is the page's
 * (web/render/src/game.ts): player object [[0x25FCEC]+0x38], focused body +0x30,
 * position [body+0x28]+0x2C. The same line in the native build, the wasm build in
 * node and the browser page, so their series compare loop for loop. */
static int pos_ok(uint32_t va)
{
    return (va >= 0x10000u && va < 0x04000000u) || (va >= 0x80000000u && va < 0x84000000u);
}
static void poslog(uint32_t rel)
{
    static int on = -1;
    static uint32_t last_rel = 0xFFFFFFFFu;
    static float last[3];
    uint32_t v;
    float p[3];

    if (on < 0)
        on = getenv("DAH_POSLOG") && *getenv("DAH_POSLOG") == '1';
    if (!on || rel == last_rel)
        return;
    last_rel = rel;
#define PL32(va) (*(volatile uint32_t *)(g_xbox_mem_offset + (uint32_t)(va)))
    uint32_t body, owner, md, st[2] = { 0, 0xFFFFFFFFu };
    static uint32_t last_st[2];
    v = PL32(0x25FCECu);
    if (!pos_ok(v) || !pos_ok(v = PL32(v + 0x38)) || !pos_ok(body = v = PL32(v + 0x30))
        || !pos_ok(v = PL32(v + 0x28)))
        return;
    /* The movement owner [body+0x130] (vtable 0x229C48) points at its active mode at
     * +0xC4: on foot vtable 0x229B80, the jetpack flight vtable 0x229A50 (measured,
     * farm_jetpack: it switches at each take-off and landing). The flight mode's state
     * machine keeps its current state at +0xD8 as a pointer to its record in the table
     * at 0x247598 (Closed, Opening, Active, Sputter, Hit, Inactive, closing). */
    if (pos_ok(owner = PL32(body + 0x130)) && pos_ok(md = PL32(owner + 0xC4))) {
        st[0] = PL32(md);
        if (st[0] == 0x229A50u) {
            uint32_t r = PL32(md + 0xD8);
            st[1] = r >= 0x247598u && r < 0x247608u ? (r - 0x247598u) / 16 : 0xFFFFFFFFu;
        }
    }
#undef PL32
    memcpy(p, (const void *)(g_xbox_mem_offset + v + 0x2C), sizeof p);
    if (!memcmp(p, last, sizeof p) && !memcmp(st, last_st, sizeof st))
        return;
    memcpy(last, p, sizeof p);
    memcpy(last_st, st, sizeof st);
    fprintf(stderr, "[POS] loop %u %.4f %.4f %.4f mode %06X jet %d\n", rel, p[0], p[1], p[2],
            st[0], (int)st[1]);
}

/* Loops since the first pad poll; sets that origin at the first call. For a source that
 * polls instead of a route (src/dah_vr_input_source.c), so both share one clock. */
uint32_t dah_route_tick(void)
{
    uint32_t now = *(volatile uint32_t *)(g_xbox_mem_offset + LOOP_COUNTER_VA);

    if (!have_origin) {
        have_origin = 1;
        origin = now;
        fprintf(stderr, "[ROUTE] first pad poll at frame counter %u\n", now);
    }
    poslog(now - origin);
    return now - origin;
}

/* Fill the XINPUT_GAMEPAD part (buttons, 8 analog, 4 sticks) for this poll.
 * Returns 0 when no route is active (use the real input). */
int dah_route_pad(uint16_t *buttons, uint8_t analog[8], int16_t sticks[4])
{
    static int last_step = -2;
    uint32_t rel, at = 0;
    int i;

    if (step_count < 0)
        load_route();
    if (step_count == 0)
        return 0;
    rel = dah_route_tick();
    for (i = 0; i < step_count; i++) {
        if (rel < at + steps[i].loops)
            break;
        at += steps[i].loops;
    }
    if (i != last_step) {
        static const int16_t none[4] = { 0, 0, 0, 0 };
        last_step = i;
        fprintf(stderr, "[ROUTE] loop %6u (planned %6u): step %d%s\n", rel,
                i < step_count ? at : at, i, i < step_count ? "" : " (route finished)");
        /* Same stream as the clips, so a clip can be placed in a window by ordering
         * rather than by an offset between two counters that drift apart. */
        dah_scene_trace_route(i, at, rel, i < step_count ? steps[i].buttons : 0,
                              i < step_count ? steps[i].sticks : none);
    }
    if (i >= step_count) {
        /* DAH_ROUTE_HANDOFF=1: once the route is done, the player's own pad takes
         * over (the browser page: the route plays the front end it cannot show). */
        static int handoff = -1;
        if (handoff < 0)
            handoff = getenv("DAH_ROUTE_HANDOFF") && *getenv("DAH_ROUTE_HANDOFF") == '1';
        if (handoff)
            return 0;
        *buttons = 0;
        memset(analog, 0, 8);
        memset(sticks, 0, 8);
        return 1;
    }
    *buttons = steps[i].buttons;
    memcpy(analog, steps[i].analog, 8);
    memcpy(sticks, steps[i].sticks, 8);
    return 1;
}

/* Frame-counter loops since the first pad poll, or -1 before it. Used by
 * DAH_SHOT_LOOP (src/dah_gpu_sdl3.c) to screenshot at route positions. */
long dah_route_loop(void)
{
    if (!have_origin)
        return -1;
    return (long)(uint32_t)(*(volatile uint32_t *)(g_xbox_mem_offset + LOOP_COUNTER_VA) - origin);
}
