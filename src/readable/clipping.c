/*
 * Clipping a line segment against a convex volume given as a list of planes
 * (Cyrus-Beck): the volume's owner holds the plane array and its count.
 */
#include "readable.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct { float x, y, z, w; } ClipVec4;

/* A plane: its normal in x, y, z and its offset in w. */
typedef ClipVec4 ClipPlane;

typedef struct {
    uint8_t  unknown_0x00[0xD4];
    uint32_t planes;            /* +0xD4  ClipPlane * */
    int32_t  plane_count;       /* +0xD8 */
} ConvexVolume;
_Static_assert(offsetof(ConvexVolume, planes) == 0xD4, "ConvexVolume layout");
_Static_assert(offsetof(ConvexVolume, plane_count) == 0xD8, "ConvexVolume layout");

/* A segment's two ends: start at +0x00, end at +0x10. */
typedef struct { ClipVec4 start, end; } ClipSegment;

/* The clip result: the entry plane's normal (+0x00), an index slot set to -1 (+0x10),
 * and the fraction along the segment (+0x14), which holds the furthest allowed
 * fraction on the way in and the entry fraction on the way out. */
typedef struct {
    ClipVec4 plane;             /* +0x00 */
    int32_t  index;             /* +0x10 */
    float    fraction;          /* +0x14 */
} ClipResult;
_Static_assert(offsetof(ClipResult, fraction) == 0x14, "ClipResult layout");

/* a point's signed distance to a plane: (x*nx + y*ny) + (z*nz + w), single precision */
static float plane_distance(const ClipPlane *plane, const ClipVec4 *p)
{
    float x = plane->x * p->x, y = plane->y * p->y, z = plane->z * p->z;
    return (y + x) + (z + plane->w);
}

/* 0x001A6210: clip the segment against every plane of the volume, last plane first.
 * Each plane gives the distances da, db of the two ends; where they differ in sign
 * the crossing is at t = da / (da - db) (x87 single precision). A plane whose start
 * is outside (da < 0, or not a number) and end inside raises the entry fraction
 * (the largest t so far; ties take the later plane, and its normal is kept); a start
 * inside and end outside lowers the exit fraction (the smallest t). Both ends outside
 * skips the plane; both inside rejects the clip (kept: the original does).
 * The clip fails when the exit falls below the entry or no entry was found.
 * On success the result holds the entry plane's normal and the entry fraction. */
static bool convex_clip_segment(const ConvexVolume *volume, const ClipSegment *segment, ClipResult *result)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    const ClipPlane *planes = GUEST(const ClipPlane, volume->planes);
    float entry = -1.0f, exit = result->fraction;
    ClipPlane entry_plane = { 0 };     /* only read once an entry was found */
    int32_t i = (int32_t)((uint32_t)volume->plane_count - 1u);

    for (; i >= 0; i--) {
        float da = plane_distance(&planes[i], &segment->start);
        float db = plane_distance(&planes[i], &segment->end);
        bool start_outside = da < zero || da != da;
        bool end_outside = db < zero || db != db;
        double t;
        if (!start_outside) {
            if (!end_outside)
                return false;
            t = x87_div(da, x87_sub(da, db));
            if (entry <= t) {
                entry = (float)t;
                entry_plane = planes[i];
            }
        } else {
            if (end_outside)
                continue;
            t = x87_div(da, x87_sub(da, db));
            if (!(exit < t))
                exit = (float)t;
        }
        if (exit < entry)
            return false;
    }
    if (entry < zero)
        return false;
    result->plane = entry_plane;
    result->fraction = entry;
    result->index = -1;
    return true;
}

/* thiscall, arguments (result byte, segment, clip result); eax ends as the result byte's
 * address (1 when the segment enters the volume) */
void clipping_glue_convex_clip_segment(void)
{
    uint32_t result_byte = guest_arg(0);
    *GUEST(uint8_t, result_byte) = convex_clip_segment(GUEST(const ConvexVolume, g_ecx),
                                                       GUEST(const ClipSegment, guest_arg(1)),
                                                       GUEST(ClipResult, guest_arg(2)));
    g_eax = result_byte;
    guest_return(12);
}

int clipping_writes_convex_clip_segment(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 1);
    return add_write_range(out, max, n, guest_arg(2), sizeof(ClipResult));
}
