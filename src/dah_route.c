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

#define LOOP_COUNTER_VA 0x0025B1DCu
#define MAX_STEPS 512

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

/* Fill the XINPUT_GAMEPAD part (buttons, 8 analog, 4 sticks) for this poll.
 * Returns 0 when no route is active (use the real input). */
int dah_route_pad(uint16_t *buttons, uint8_t analog[8], int16_t sticks[4])
{
    static int last_step = -2;
    uint32_t now, rel, at = 0;
    int i;

    if (step_count < 0)
        load_route();
    if (step_count == 0)
        return 0;
    now = *(volatile uint32_t *)(g_xbox_mem_offset + LOOP_COUNTER_VA);
    if (!have_origin) {
        have_origin = 1;
        origin = now;
        fprintf(stderr, "[ROUTE] first pad poll at frame counter %u\n", now);
    }
    rel = now - origin;
    for (i = 0; i < step_count; i++) {
        if (rel < at + steps[i].loops)
            break;
        at += steps[i].loops;
    }
    if (i != last_step) {
        last_step = i;
        fprintf(stderr, "[ROUTE] loop %6u (planned %6u): step %d%s\n", rel,
                i < step_count ? at : at, i, i < step_count ? "" : " (route finished)");
    }
    if (i >= step_count) {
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
