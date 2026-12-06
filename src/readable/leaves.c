/*
 * Leaf routines: no calls, no jumps out, a few dozen instructions at most.
 * Accessors, flag tests, small record and array helpers, short vector math,
 * grouped in batches in the order they were done. A routine moves to a topic
 * file once its topic is known well enough to have one.
 */
#include "readable.h"
#include <string.h>

/* Declare [va, va + len) in ranges of at most 512 bytes. Returns the new
 * count, or -1 when that would take more than `max` ranges. */
static int leaves_add_range(GuestRange *out, int max, int n, uint32_t va, uint32_t len)
{
    while (len) {
        uint32_t part = len > 512 ? 512 : len;
        if (n < 0 || n >= max)
            return -1;
        out[n].va = va;
        out[n].len = part;
        n++;
        va += part;
        len -= part;
    }
    return n;
}

/* ------------------------------------------------------------ batch 1 */

/* 0x000D78C0: set the 3x3 rotation part of a 3x4 matrix (rows of four
 * floats, 16 bytes apart) to the identity. The 1.0 is the float constant at
 * 0x00225C28, copied as it is; the fourth column (+0x0C, +0x1C, +0x2C) is
 * left alone. eax is untouched. */
#define CONST_ONE_VA 0x00225C28u

static void mat34_set_rotation_identity(uint32_t m)
{
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            GUEST_U32(m + 16u * r + 4u * c) = r == c ? one : 0u;
}

void leaves_glue_mat34_set_rotation_identity(void)
{
    mat34_set_rotation_identity(g_ecx);
    guest_return(0);
}

int leaves_writes_ecx_30(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x30); }

/* 0x00117320: bit 4 of the flags at +0xA8, as 0 or 1. */
void leaves_glue_flags_a8_bit4(void)
{
    g_eax = (GUEST_U32(g_ecx + 0xA8u) >> 4) & 1u;
    guest_return(0);
}

int leaves_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0011EFF0: 1 when the byte at +0x12D is set, or the flags at +0x11C have
 * bit 30 or bit 31 set; else 0. */
void leaves_glue_flag_12d_or_flags_11c(void)
{
    uint32_t f = GUEST_U32(g_ecx + 0x11Cu);
    g_eax = (*GUEST(uint8_t, g_ecx + 0x12Du) || (f & 0x40000000u) || (f & 0x80000000u)) ? 1u : 0u;
    guest_return(0);
}

/* 0x000FF250: record `index` (ecx) of the table of 0x248-byte records that
 * *0x00258544 points to. ecx is left holding the table. */
#define RECORD_248_TABLE 0x00258544u

void leaves_glue_record_248_at(void)
{
    uint32_t table = GUEST_U32(RECORD_248_TABLE);
    g_eax = g_ecx * 0x248u + table;
    g_ecx = table;
    guest_return(0);
}

/* 0x001347D0: mirror a frame: swap the dwords at +0x1C/+0x20 and at
 * +0x28/+0x2C, and replace the three floats at +0x0C..+0x14 by 0 - value
 * (a subtraction, so +0.0 stays +0.0: not a sign flip). eax is left = the
 * old +0x28 (the second swap's first load). */
static uint32_t frame_mirror(uint32_t f)
{
    uint32_t a = GUEST_U32(f + 0x1Cu), b = GUEST_U32(f + 0x20u);
    float zero = 0.0f;
    GUEST_U32(f + 0x1Cu) = b;
    GUEST_U32(f + 0x20u) = a;
    for (uint32_t off = 0x0Cu; off <= 0x14u; off += 4u)
        *GUEST(float, f + off) = zero - *GUEST(float, f + off);
    a = GUEST_U32(f + 0x28u);
    b = GUEST_U32(f + 0x2Cu);
    GUEST_U32(f + 0x28u) = b;
    GUEST_U32(f + 0x2Cu) = a;
    return a;
}

void leaves_glue_frame_mirror(void)
{
    g_eax = frame_mirror(g_ecx);
    guest_return(0);
}

int leaves_writes_ecx_c_24(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 0x24); }

/* 0x00043610: 1 when the float at +0x58 is <= the constant at 0x00225C20
 * (an x87 compare: false for NaN), or the object at +0x18 exists and its
 * first dword is the id 0xE4A4EAC2; else 0. */
#define CONST_225C20 0x00225C20u
#define ID_E4A4EAC2  0xE4A4EAC2u

static int value_58_low_or_kind(uint32_t self)
{
    uint32_t p;
    if ((double)*GUEST(float, self + 0x58u) <= (double)*GUEST(float, CONST_225C20))
        return 1;
    p = GUEST_U32(self + 0x18u);
    return p && GUEST_U32(p) == ID_E4A4EAC2;
}

void leaves_glue_value_58_low_or_kind(void)
{
    g_eax = (uint32_t)value_58_low_or_kind(g_ecx);
    guest_return(0);
}

/* 0x0009A230: is the id (argument) one of five? The answer is written to al
 * only (`mov al, 1` / `sete al`), so the rest of eax is the id's. */
static int is_one_of_five_ids(uint32_t id)
{
    return id == 0x71C8DF8Fu || id == 0x9D4EA2E9u || id == 0x1DE7E3DAu
        || id == 0x3BE6820Cu || id == 0xA75FFAEBu;
}

void leaves_glue_is_one_of_five_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | (uint32_t)is_one_of_five_ids(id);
    guest_return(4);
}

/* 0x000E8640: append a four-dword command {0xA73B0E2E, a, b, c} to the
 * dword array at +0xC8, at the index kept at +0xC4, then advance the index
 * by 4. Every store reloads the index and the array (kept). eax is left =
 * the index before the advance. No bounds check. */
#define CMD_A73B0E2E 0xA73B0E2Eu

static uint32_t command_push4(uint32_t self, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t v[4] = { CMD_A73B0E2E, a, b, c }, idx = 0;
    for (int i = 0; i < 4; i++) {
        idx = GUEST_U32(self + 0xC4u);
        GUEST_U32(GUEST_U32(self + 0xC8u) + idx * 4u + 4u * (uint32_t)i) = v[i];
    }
    GUEST_U32(self + 0xC4u) = idx + 4u;
    return idx;
}

void leaves_glue_command_push4(void)
{
    g_eax = command_push4(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

int leaves_writes_command_push4(GuestRange *out, int max)
{
    uint32_t idx = GUEST_U32(g_ecx + 0xC4u);
    int n = leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xC4u, 4);
}

/* 0x000F88F0: 1 when point p (argument 0) moved by d (argument 1) stays at
 * or above 0 on both axes and p is below the limits at 0x00285D50 (x) and
 * 0x00285D54 (y); else 0. SSE compares: anything unordered gives 0. */
#define LIMIT_X_VA 0x00285D50u
#define LIMIT_Y_VA 0x00285D54u

static int point_in_limits(const float *p, const float *d)
{
    float lx = *GUEST(float, LIMIT_X_VA), ly = *GUEST(float, LIMIT_Y_VA);
    float sx = p[0] + d[0], sy;
    if (!(sx >= 0.0f) || !(lx > p[0]))
        return 0;
    sy = d[1] + p[1];
    return (sy >= 0.0f) && (ly > p[1]);
}

void leaves_glue_point_in_limits(void)
{
    g_eax = (uint32_t)point_in_limits(GUEST(float, guest_arg(0)), GUEST(float, guest_arg(1)));
    guest_return(8);
}

/* A table of 20-byte handle entries at 0x0027E73C: {use count, object, ...}
 * (0x000E6410 counts uses at +0, this one reads the object at +4). */
#define HANDLE_TABLE_VA 0x0027E740u    /* &table[0].object */

/* 0x000E65A0: is the slot named by the 16-bit handle in cx in use? A
 * negative handle or one with bit 14 set answers 1 at once, in al only (the
 * rest of eax is what the caller left there). Otherwise: 1 when the entry's
 * object has a nonzero +0x1C. */

void leaves_glue_handle_in_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (h < 0 || (h & 0x4000)) {
        g_eax = (g_eax & ~0xFFu) | 1u;
    } else {
        uint32_t obj = GUEST_U32(HANDLE_TABLE_VA + 20u * (uint32_t)(int32_t)h);
        g_eax = GUEST_U32(obj + 0x1Cu) != 0;
    }
    guest_return(0);
}

/* 0x00172640: element i (argument) of an array of 48-byte records at this. */
void leaves_glue_record48_at(void)
{
    g_eax = g_ecx + guest_arg(0) * 48u;
    guest_return(4);
}

/* 0x00011630: copy a 3-float vector (argument 0) into the child at +0x10,
 * at +0x2C, and set its dirty flag 1 (+0x4C). The second argument is
 * unused. eax = the child. */
void leaves_glue_child_10_set_2c(void)
{
    uint32_t child = GUEST_U32(g_ecx + 0x10u), src = guest_arg(0);
    for (uint32_t i = 0; i < 3; i++)
        GUEST_U32(child + 0x2Cu + 4u * i) = GUEST_U32(src + 4u * i);
    GUEST_U32(child + 0x4Cu) |= 1u;
    g_eax = child;
    guest_return(8);
}

int leaves_writes_child_10_set_2c(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x10u) + 0x2Cu, 0x24);
}

/* 0x00011F40: store the argument at +0x48 of the child at +0x28 and set its
 * dirty flag 4 (+0x4C). eax = the child. */
void leaves_glue_child_28_set_48(void)
{
    uint32_t child = GUEST_U32(g_ecx + 0x28u);
    GUEST_U32(child + 0x48u) = guest_arg(0);
    GUEST_U32(child + 0x4Cu) |= 4u;
    g_eax = child;
    guest_return(4);
}

int leaves_writes_child_28_set_48(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x28u) + 0x48u, 8);
}

/* 0x000C6FE0: remove the null entries of a dword array {data, count}
 * (pointer in eax: a register argument), keeping the order. Walks from the
 * end; each removal decrements the count, then moves the rest down one,
 * reloading data and count at every step (kept). eax is unchanged. */
static void ptr_array_compact(uint32_t arr)
{
    for (int32_t i = (int32_t)GUEST_U32(arr + 4u) - 1; i >= 0; i--) {
        if (GUEST_U32(GUEST_U32(arr) + 4u * (uint32_t)i) != 0)
            continue;
        GUEST_U32(arr + 4u) = GUEST_U32(arr + 4u) - 1u;
        for (int32_t j = i; j < (int32_t)GUEST_U32(arr + 4u); j++) {
            uint32_t data = GUEST_U32(arr);
            GUEST_U32(data + 4u * (uint32_t)j) = GUEST_U32(data + 4u * (uint32_t)j + 4u);
        }
    }
}

void leaves_glue_ptr_array_compact(void)
{
    ptr_array_compact(g_eax);
    guest_return(0);
}

int leaves_writes_ptr_array_compact(GuestRange *out, int max)
{
    int32_t count = (int32_t)GUEST_U32(g_eax + 4u);
    int n = leaves_add_range(out, max, 0, g_eax + 4u, 4);
    if (count > 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_eax), (uint32_t)count * 4u);
    return n;
}

/* 0x00123760: does the array of 8-byte records at +0x30 (count +0x34,
 * signed) have one whose first dword is `key` (argument 1)? The answer goes
 * to the byte argument 0 points to; eax = that pointer. */
static int record8_contains(uint32_t self, uint32_t key)
{
    int32_t count = (int32_t)GUEST_U32(self + 0x34u);
    uint32_t rec = GUEST_U32(self + 0x30u);
    for (int32_t i = 0; i < count; i++, rec += 8u)
        if (GUEST_U32(rec) == key)
            return 1;
    return 0;
}

void leaves_glue_record8_contains(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)record8_contains(g_ecx, guest_arg(1));
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg0_byte(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 1); }

/* 0x000B8C00: out (this) = the 3x4 matrix m (argument 0, three rows of four
 * floats, 16-byte aligned) applied to v (argument 1): lane i = (m[i][0] v.x +
 * m[i][1] v.y) + m[i][2] v.z, in SSE single precision; lane 3 repeats row 2.
 * eax is left = v. */
static void mat34_rotate_vec(float *out, const float *m, const float *v)
{
    float r[4];
    for (int i = 0; i < 4; i++) {
        const float *row = m + 4 * (i < 3 ? i : 2);
        r[i] = (row[0] * v[0] + row[1] * v[1]) + row[2] * v[2];
    }
    memcpy(out, r, sizeof r);
}

void leaves_glue_mat34_rotate_vec(void)
{
    uint32_t v = guest_arg(1);
    mat34_rotate_vec(GUEST(float, g_ecx), GUEST(const float, guest_arg(0)), GUEST(const float, v));
    g_eax = v;
    guest_return(8);
}

int leaves_writes_ecx_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 16); }

/* ------------------------------------------------------------ batch 2 */

/* 0x000FDB40: append a 20-byte value (argument 1) to a doubly linked list
 * with a free list of nodes. List (this): +0x00 the sentinel's next, +0x04
 * its prev (the tail), +0x08 a counter, +0x1C the free list, +0x20 the
 * count. Node: {next, prev, 20 bytes of value}. The node comes off the free
 * list unchecked (an empty free list faults in the original too). *out
 * (argument 0) = the node; eax = out. Both counters go up. */
typedef struct {
    uint32_t next, prev;          /* +0x00, +0x04 */
    uint32_t value[5];            /* +0x08 .. +0x1B */
} ListNode20;

static uint32_t list20_append(uint32_t list, uint32_t out, uint32_t src)
{
    uint32_t tail = GUEST_U32(list + 4u), node;
    ListNode20 *n;
    GUEST_U32(list + 8u) = GUEST_U32(list + 8u) + 1u;
    node = GUEST_U32(list + 0x1Cu);
    GUEST_U32(list + 0x1Cu) = GUEST_U32(node);
    n = GUEST(ListNode20, node);
    n->prev = tail;
    n->next = list;
    for (int i = 0; i < 5; i++)
        n->value[i] = GUEST_U32(src + 4u * (uint32_t)i);
    GUEST_U32(list + 4u) = node;
    GUEST_U32(tail) = node;           /* the old tail's next (the sentinel's, if empty) */
    GUEST_U32(list + 0x20u) = GUEST_U32(list + 0x20u) + 1u;
    GUEST_U32(out) = node;
    return out;
}

void leaves_glue_list20_append(void)
{
    g_eax = list20_append(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int leaves_writes_list20_append(GuestRange *out, int max)
{
    uint32_t node = GUEST_U32(g_ecx + 0x1Cu);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x24);
    n = leaves_add_range(out, max, n, node, sizeof(ListNode20));
    n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x00123640: set a direction and a scalar: the vector (argument 0, aligned
 * 16 bytes) goes to +0x10, its length sqrt(z^2 + (y^2 + x^2)) (SSE single)
 * to +0x24, and the float argument 1 to +0x08. The original computes the
 * length in a realigned stack frame and leaves eax pointing into it:
 * ((esp - 4) & ~15) - 0x20 + 0x0C, with esp at entry -- kept. */
static float vec3_length_sse(const float *v)
{
    float x2 = v[0] * v[0], y2 = v[1] * v[1], z2 = v[2] * v[2];
    return __builtin_sqrtf(z2 + (y2 + x2));
}

void leaves_glue_set_direction_and_scalar(void)
{
    uint32_t src = guest_arg(0);
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(g_ecx + 0x10u + 4u * i) = GUEST_U32(src + 4u * i);
    *GUEST(float, g_ecx + 0x24u) = vec3_length_sse(GUEST(const float, src));
    GUEST_U32(g_ecx + 8u) = guest_arg(1);
    g_eax = ((g_esp - 4u) & ~15u) - 0x20u + 0x0Cu;
    guest_return(8);
}

int leaves_writes_ecx_8_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 0x20); }

/* 0x000B75D0: pick one end of a segment by a direction. this holds the ends
 * a (+0x10) and b (+0x20); with n the direction (argument 0) and
 * d = (b - a) * n lane by lane, s = d.z + (d.y + d.x) (SSE single). When s
 * is below the constant at 0x00225C20 (x87 compare), out (argument 1) = a
 * with w = 0x3F000000 (0.5); otherwise -- NaN included -- out = b with
 * w = 0x3F000010, a float just above 0.5 (the original ORs 0x10 in; kept).
 * eax = that w. */
static uint32_t segment_pick_end(uint32_t self, const float *n, uint32_t out)
{
    const float *a = GUEST(const float, self + 0x10u), *b = GUEST(const float, self + 0x20u);
    float dx = (b[0] - a[0]) * n[0], dy = (b[1] - a[1]) * n[1], dz = (b[2] - a[2]) * n[2];
    float s = dz + (dy + dx);
    uint32_t from, w;
    /* test ah, 5; jp: a when exactly C0 of {C0, C2} is set (s < c) */
    if ((x87_compare(s, *GUEST(float, CONST_225C20)) & (X87_C0 | X87_C2)) == X87_C0)
        from = self + 0x10u, w = 0x3F000000u;
    else
        from = self + 0x20u, w = 0x3F000010u;
    for (uint32_t i = 0; i < 3; i++)
        GUEST_U32(out + 4u * i) = GUEST_U32(from + 4u * i);
    GUEST_U32(out + 12u) = w;
    return w;
}

void leaves_glue_segment_pick_end(void)
{
    g_eax = segment_pick_end(g_ecx, GUEST(const float, guest_arg(0)), guest_arg(1));
    guest_return(8);
}

int leaves_writes_arg1_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 16); }

/* 0x0004F710: 1 when the id of the object at +0xD8 is 0x279E961B or
 * 0x65E86346; else 0. */
void leaves_glue_kind_d8_is_one_of_two(void)
{
    uint32_t id = GUEST_U32(GUEST_U32(g_ecx + 0xD8u));
    g_eax = id == 0x279E961Bu || id == 0x65E86346u;
    guest_return(0);
}

/* 0x0018A4E0: copy 16 bytes (argument 0, aligned) to +0x10. eax = argument. */
void leaves_glue_set_vec4_10(void)
{
    uint32_t src = guest_arg(0);
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(g_ecx + 0x10u + 4u * i) = GUEST_U32(src + 4u * i);
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_10_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 16); }

/* 0x0004F6F0: is the id of the object at +0xD8 anything but 0xF1BE7E52?
 * Answer in al; the rest of eax is the object pointer's. */
void leaves_glue_kind_d8_is_not_f1be7e52(void)
{
    uint32_t obj = GUEST_U32(g_ecx + 0xD8u);
    uint32_t ne = GUEST_U32(obj) != 0xF1BE7E52u;
    g_eax = (obj & ~0xFFu) | ne;
    g_ecx = ne;
    guest_return(0);
}

/* 0x00172630: element i (argument) of an array of 32-byte records at this. */
void leaves_glue_record32_at(void)
{
    g_eax = g_ecx + (guest_arg(0) << 5);
    guest_return(4);
}

/* 0x000FF180: a float of the 0x248-byte record whose index this holds (its
 * first dword): entry i (argument) of a 12-byte stride table at +0x14C of
 * the record, first float. x87 result. eax = i. */
void leaves_glue_record_248_float_14c(void)
{
    uint32_t i = guest_arg(0);
    uint32_t rec = GUEST_U32(g_ecx) * 0x248u + GUEST_U32(RECORD_248_TABLE);
    double v = *GUEST(float, rec + i * 12u + 0x14Cu);
    g_eax = i;
    g_ecx = rec;
    g_edx = i * 3u;
    guest_return(4);
    guest_return_st0(v);
}

/* 0x000B8B80: out (this) = rows 0-2 of the 4x4 matrix m (argument 0)
 * applied to p - row 3 (p = argument 1): a point into the frame of a rigid
 * transform whose rotation rows are orthonormal. Lane i = (m[i][0] d.x +
 * m[i][1] d.y) + m[i][2] d.z, SSE single; lane 3 repeats row 2. eax = m. */
void leaves_glue_mat4_point_to_local(void)
{
    uint32_t m = guest_arg(0), p = guest_arg(1);
    const float *mf = GUEST(const float, m), *pf = GUEST(const float, p);
    float d[4] = { pf[0] - mf[12], pf[1] - mf[13], pf[2] - mf[14], pf[3] - mf[15] };
    mat34_rotate_vec(GUEST(float, g_ecx), mf, d);
    g_eax = m;
    g_edx = p;
    guest_return(8);
}

/* 0x0006DC80: a cooldown. now = the float at +0x0C of the object at
 * *0x00286768; when now - last (+0x58) is not below the interval (+0x54),
 * last := now and al = 1; otherwise al = 0. x87: the difference is rounded
 * to the precision control, a NaN difference counts as "below". eax is the
 * object pointer with fnstsw's status word over its low 16 bits (taken with
 * now still on the x87 stack) and the answer in al. */
#define CLOCK_HOLDER 0x00286768u

void leaves_glue_cooldown_elapsed(void)
{
    uint32_t clock = GUEST_U32(CLOCK_HOLDER);
    double now = *GUEST(float, clock + 0x0Cu);
    double diff = x87_round(now - (double)*GUEST(float, g_ecx + 0x58u));
    uint16_t cc, sw;
    g_fp_top = (g_fp_top + 7) & 7;          /* now stays pushed across the compare */
    g_fp_stack[g_fp_top] = now;
    cc = x87_compare(diff, *GUEST(float, g_ecx + 0x54u));
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    if (cc & X87_C0) {
        g_eax = (clock & 0xFFFF0000u) | (sw & 0xFF00u);
    } else {
        *GUEST(float, g_ecx + 0x58u) = (float)now;
        g_eax = (clock & 0xFFFF0000u) | (sw & 0xFF00u) | 1u;
    }
    guest_return(0);
}

int leaves_writes_ecx_58_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x58u, 4); }

/* ------------------------------------------------------------ batch 3 */

#define CONST_225C28_F (*GUEST(float, CONST_ONE_VA))     /* 1.0 */
#define LOD_GLOBALS_VA 0x00250E60u                       /* see small.c */
#define CONST_225C20_F (*GUEST(float, CONST_225C20))     /* 0.0 */

/* 0x0005BC30: blend toward a target. k = clamp(rate * scale, lo, 1) with
 * scale at +0x08, lo the constant at 0x00225C20, 1 the one at 0x00225C28;
 * the product (stored as a float over the rate's own argument slot -- kept)
 * at or below lo, or NaN, gives lo. +0x04 := k, and
 * value (+0x00) := (1 - k) * value + k * target. x87, every step rounded to
 * the precision control. Arguments target, rate; ret 8. eax keeps its upper
 * half and holds fnstsw's status word below: from the first compare when k
 * is lo, else from the second (taken with the product still pushed). */
void leaves_glue_blend_toward(void)
{
    uint32_t self = g_ecx;
    float *rate_slot = GUEST(float, g_esp + 8u);
    float t = (float)x87_round((double)*rate_slot * *GUEST(float, self + 8u));
    double k;
    uint16_t cc, sw;
    *rate_slot = t;
    cc = x87_compare(CONST_225C20_F, t);
    sw = x87_status_word();
    if ((cc & (X87_C0 | X87_C2)) != X87_C0) {           /* lo >= t, or NaN */
        k = CONST_225C20_F;
    } else {
        g_fp_top = (g_fp_top + 7) & 7;                   /* t pushed */
        g_fp_stack[g_fp_top] = t;
        cc = x87_compare(t, CONST_225C28_F);
        sw = x87_status_word();
        g_fp_top = (g_fp_top + 1) & 7;
        k = (cc & (X87_C0 | X87_C3)) ? (double)t : (double)CONST_225C28_F;
    }
    *GUEST(float, self + 4u) = (float)k;
    {
        double a = x87_round(x87_round(1.0 - k) * *GUEST(float, self));
        double b = x87_round(k * *GUEST(float, g_esp + 4u));
        *GUEST(float, self) = (float)x87_round(a + b);
    }
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
}

int leaves_writes_ecx_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 8); }

/* 0x00017ED0: a timer that, once run out, drives a value. While the timer
 * (+0x08) is not below the constant lo (0x00225C20), it counts down by dt
 * (argument). Once below (or NaN), value (+0x00) := clamp(dt * rate (+0x0C)
 * + value, lo, max (+0x04)): at or below lo, or NaN, gives lo; above max
 * gives max (a NaN against max keeps the value). x87, rounded to the
 * precision control. eax: fnstsw's status word over the low half -- over the
 * caller's upper half on the countdown path, over max's on the other, taken
 * with the value still pushed. ret 4. */
void leaves_glue_timer_then_drive(void)
{
    uint32_t self = g_ecx;
    double dt = *GUEST(float, g_esp + 4u);
    uint16_t cc = x87_compare(*GUEST(float, self + 8u), CONST_225C20_F);
    if (!(cc & X87_C0)) {
        *GUEST(float, self + 8u) = (float)x87_round((double)*GUEST(float, self + 8u) - dt);
        g_eax = (g_eax & 0xFFFF0000u) | x87_status_word();
    } else {
        uint32_t max_bits = GUEST_U32(self + 4u);
        float max;
        double v = x87_round(x87_round(dt * *GUEST(float, self + 0x0Cu)) + *GUEST(float, self));
        uint16_t sw;
        memcpy(&max, &max_bits, 4);
        cc = x87_compare(CONST_225C20_F, v);
        if ((cc & (X87_C0 | X87_C2)) != X87_C0)          /* lo >= v, or NaN */
            v = CONST_225C20_F;
        g_fp_top = (g_fp_top + 7) & 7;                   /* v stays pushed for fcom */
        g_fp_stack[g_fp_top] = v;
        cc = x87_compare(v, max);
        sw = x87_status_word();
        g_fp_top = (g_fp_top + 1) & 7;
        if (!(cc & (X87_C0 | X87_C3)))                   /* v > max */
            v = max;
        *GUEST(float, self) = (float)v;
        g_eax = (max_bits & 0xFFFF0000u) | sw;
    }
    guest_return(4);
}

int leaves_writes_ecx_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

/* 0x0001A8A0: does slot i (argument) of the 0x70-byte entry array of the
 * object at +0x0C (array at its +0x08) hold an object whose +0x20 is set?
 * 0 when the array or the entry is null. ret 4. */
void leaves_glue_slot_70_has_20(void)
{
    uint32_t arr = GUEST_U32(GUEST_U32(g_ecx + 0x0Cu) + 8u), e;
    g_eax = 0;
    if (arr && (e = GUEST_U32(arr + guest_arg(0) * 0x70u)) != 0 && GUEST_U32(e + 0x20u))
        g_eax = 1;
    guest_return(4);
}

/* 0x000E6410: count one more use of the handle in cx (bit 14 ignored);
 * a negative handle does nothing. ax is left = the handle (the upper half of
 * eax is the caller's). */
void leaves_glue_handle_add_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    g_eax = (g_eax & 0xFFFF0000u) | (g_ecx & 0xFFFFu);
    if (h >= 0) {
        uint32_t i = (uint32_t)((int32_t)h & ~0x4000);
        GUEST_U32(HANDLE_TABLE_VA - 4u + 20u * i) += 1u;
        g_edx = i * 5u;
    }
    guest_return(0);
}

int leaves_writes_handle_add_use(GuestRange *out, int max)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (h < 0)
        return 0;
    return leaves_add_range(out, max, 0, HANDLE_TABLE_VA - 4u + 20u * (uint32_t)((int32_t)h & ~0x4000), 4);
}

/* 0x000F4670: where segment a-b (arguments 1, 2) crosses the height h at
 * +0x34 (z). With d0 = h - a.z and d1 = b.z - a.z (SSE single): when 0 > d0
 * or d0 > d1 the answer is no (al = 0, the rest of eax is a's address).
 * Otherwise f = d0 * (1 / d1) goes to +0x884 and out (argument 0) =
 * (a.xy + (b.xy - a.xy) f, h); al = 1 over h's bits. ret 12. */
static int segment_cross_height(uint32_t self, float *out, const float *a, const float *b)
{
    float h = *GUEST(float, self + 0x34u);
    float d0 = h - a[2], d1 = b[2] - a[2], f;
    if (0.0f > d0 || d0 > d1)
        return 0;
    f = d0 * (CONST_225C28_F / d1);
    *GUEST(float, self + 0x884u) = f;
    out[0] = (b[0] - a[0]) * f + a[0];
    out[1] = (b[1] - a[1]) * *GUEST(float, self + 0x884u) + a[1];
    memcpy(&out[2], GUEST(uint32_t, self + 0x34u), 4);
    return 1;
}

void leaves_glue_segment_cross_height(void)
{
    uint32_t out = guest_arg(0), a = guest_arg(1);
    if (segment_cross_height(g_ecx, GUEST(float, out), GUEST(const float, a), GUEST(const float, guest_arg(2))))
        g_eax = (GUEST_U32(g_ecx + 0x34u) & ~0xFFu) | 1u;
    else
        g_eax = a & ~0xFFu;
    guest_return(12);
}

int leaves_writes_segment_cross_height(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x884u, 4);
    return leaves_add_range(out, max, n, guest_arg(0), 12);
}

/* 0x000B0D20: lerp(a, b, t) = (1 - t) a + b t, x87, each step rounded to
 * the precision control. Arguments a, b, t; ret 12; result in ST0. */
static double lerp_x87(double a, double b, double t)
{
    return x87_round(x87_round(x87_round(CONST_225C28_F - t) * a) + x87_round(b * t));
}

void leaves_glue_lerp(void)
{
    double r = lerp_x87(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), *GUEST(float, g_esp + 12u));
    guest_return(12);
    guest_return_st0(r);
}

/* 0x00132900: the position (4 dwords) of this: from the transform of the
 * attached object (+0x20 -> +0x3C, its +0x30) when there is one, else the
 * copy kept at +0x34. Into out (argument); eax = out. ret 4. */
void leaves_glue_position_from_attached(void)
{
    uint32_t out = guest_arg(0), att = GUEST_U32(g_ecx + 0x20u);
    uint32_t src = att ? GUEST_U32(att + 0x3Cu) + 0x30u : g_ecx + 0x34u;
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(out + 4u * i) = GUEST_U32(src + 4u * i);
    if (!att) {
        g_edx = GUEST_U32(g_ecx + 0x3Cu);
        g_ecx = GUEST_U32(g_ecx + 0x40u);
    }
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 16); }

/* 0x00012A70: flags: *0x00235C80 when +0xF4 is set, else *0x00235C84, with
 * 0x11104 ORed in. */
void leaves_glue_flags_by_f4(void)
{
    g_eax = GUEST_U32(GUEST_U32(g_ecx + 0xF4u) ? 0x00235C80u : 0x00235C84u) | 0x11104u;
    guest_return(0);
}

/* ------------------------------------------------------------ batch 4 */

/* 0x000E2B90: clamp a + b (arguments) to [0, count - 1], count at +0x38
 * (signed; done with a mask: v <= 0 gives 0). ret 8. */
void leaves_glue_clamp_sum_to_count(void)
{
    int32_t last = (int32_t)GUEST_U32(g_ecx + 0x38u) - 1;
    int32_t v = (int32_t)(guest_arg(0) + guest_arg(1));
    uint32_t mask = v <= 0 ? 0u : 0xFFFFFFFFu;
    v = (int32_t)((uint32_t)v & mask);
    g_eax = (uint32_t)(v > last ? last : v);
    g_ecx = (uint32_t)v;
    g_edx = mask;
    guest_return(8);
}

/* 0x000E6720: interleave the low bits of x (ecx) and y (edx): na bits of x
 * and nb bits of y (arguments), alternating x, y while both last, then the
 * rest of the longer one. Each bit is taken by an arithmetic shift right;
 * shift counts past 31 wrap, as x86 shifts do. A Morton-style code. ret 8. */
static uint32_t bits_interleave(int32_t x, int32_t y, int32_t na, int32_t nb)
{
    uint32_t r = 0, pos = 0;
    while (na > 0 || nb > 0) {
        if (na > 0) {
            r |= ((uint32_t)x & 1u) << (pos++ & 31u);
            x >>= 1;
            na--;
        }
        if (nb > 0) {
            r |= ((uint32_t)y & 1u) << (pos++ & 31u);
            y >>= 1;
            nb--;
        }
    }
    return r;
}

void leaves_glue_bits_interleave(void)
{
    g_eax = bits_interleave((int32_t)g_ecx, (int32_t)g_edx, (int32_t)guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
}

/* 0x000D3020: is +0x0C nonzero? */
void leaves_glue_nonzero_0c(void)
{
    g_edx = GUEST_U32(g_ecx + 0x0Cu);
    g_eax = g_edx != 0;
    guest_return(0);
}

/* 0x000F8C10: find the pair (a = ecx, b = edx) in the global pair set
 * (*0x00285D48, see containers.c: a circular list of {next, prev, a, b}
 * through a sentinel). Returns the pair's address (node + 8), or 0. */
#define PAIR_SET_HOLDER_VA 0x00285D48u

static uint32_t pair_set_find(uint32_t a, uint32_t b)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER_VA);
    for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n))
        if (GUEST_U32(n + 8u) == a && GUEST_U32(n + 12u) == b)
            return n + 8u;
    return 0;
}

void leaves_glue_pair_set_find(void)
{
    g_eax = pair_set_find(g_ecx, g_edx);
    guest_return(0);
}

/* 0x000B7650: gather points by 16-bit offsets: for each of the count
 * (argument 1) offsets (argument 0), out (argument 2) gets the 16 bytes at
 * this + offset + 0x10, with its w replaced by offset | 0x3F000000 (a float
 * in [0.5, 0.5039)) -- the offset rides along in the w bits. eax is left =
 * the end of out, or count - 1 when count <= 0. ret 12. */
#define W_TAG 0x3F000000u

void leaves_glue_gather_tagged_points(void)
{
    uint32_t idx = guest_arg(0), out = guest_arg(2);
    int32_t count = (int32_t)guest_arg(1);
    if (count - 1 < 0) {
        g_eax = (uint32_t)(count - 1);
    } else {
        for (int32_t i = 0; i < count; i++, idx += 2u, out += 16u) {
            uint32_t off = *GUEST(uint16_t, idx);
            for (uint32_t k = 0; k < 4; k++)
                GUEST_U32(out + 4u * k) = GUEST_U32(off + g_ecx + 0x10u + 4u * k);
            GUEST_U32(out + 12u) = *GUEST(uint16_t, idx) | W_TAG;
        }
        g_eax = out;
        g_edx = idx;
    }
    guest_return(12);
}

int leaves_writes_tagged_points(GuestRange *out, int max)
{
    int32_t count = (int32_t)guest_arg(1);
    if (count <= 0)
        return 0;
    if (count > 7 * 32)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(2), (uint32_t)count * 16u);
}

/* 0x000A7050: copy 20 bytes (argument) into this; eax = this. ret 4. */
void leaves_glue_copy_20(void)
{
    uint32_t src = guest_arg(0);
    for (uint32_t i = 0; i < 5; i++)
        GUEST_U32(g_ecx + 4u * i) = GUEST_U32(src + 4u * i);
    g_eax = g_ecx;
    g_ecx = GUEST_U32(src + 0x10u);
    guest_return(4);
}

int leaves_writes_ecx_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 20); }

/* 0x000B7120: like 0x000B7650, but each output is the vector at +0x10
 * scaled lane by lane by entry `index` of the 16-byte table at 0x00230D30
 * (SSE single), w then replaced by index | 0x3F000000. Same eax. ret 12. */
#define SCALE_TABLE_VA 0x00230D30u

void leaves_glue_scaled_tagged_points(void)
{
    uint32_t idx = guest_arg(0), out = guest_arg(2);
    int32_t count = (int32_t)guest_arg(1);
    if (count - 1 < 0) {
        g_eax = (uint32_t)(count - 1);
    } else {
        for (int32_t i = 0; i < count; i++, idx += 2u, out += 16u) {
            const float *v = GUEST(const float, g_ecx + 0x10u);
            const float *s = GUEST(const float, SCALE_TABLE_VA + 16u * *GUEST(uint16_t, idx));
            float r[4] = { v[0] * s[0], v[1] * s[1], v[2] * s[2], v[3] * s[3] };
            memcpy(GUEST(float, out), r, sizeof r);
            GUEST_U32(out + 12u) = *GUEST(uint16_t, idx) | W_TAG;
        }
        g_eax = out;
        g_edx = idx;
    }
    guest_return(12);
}

/* 0x000B8C70: out (this) = m (argument 0, three rows of four floats) times
 * v (argument 1) as a combination of rows: (m0 v.x + m1 v.y) + m2 v.z, all
 * four lanes, SSE single. eax = m. ret 8. */
void leaves_glue_mat3_combine_rows(void)
{
    uint32_t m = guest_arg(0);
    const float *mf = GUEST(const float, m), *v = GUEST(const float, guest_arg(1));
    float r[4];
    for (int i = 0; i < 4; i++)
        r[i] = (mf[i] * v[0] + mf[4 + i] * v[1]) + mf[8 + i] * v[2];
    memcpy(GUEST(float, g_ecx), r, sizeof r);
    g_eax = m;
    guest_return(8);
}

/* ------------------------------------------------------------ batch 5 */

static void copy_dwords(uint32_t dst, uint32_t src, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        GUEST_U32(dst + 4u * i) = GUEST_U32(src + 4u * i);
}

/* 0x000B7690: out (argument) := the 16 bytes at +0x20. eax = out. ret 4. */
void leaves_glue_get_vec4_20(void)
{
    uint32_t out = guest_arg(0);
    copy_dwords(out, g_ecx + 0x20u, 4);
    g_eax = out;
    guest_return(4);
}

/* 0x00165710: out (argument) := the 16 bytes at +0x10. eax = out. ret 4. */
void leaves_glue_get_vec4_10(void)
{
    uint32_t out = guest_arg(0);
    copy_dwords(out, g_ecx + 0x10u, 4);
    g_eax = out;
    guest_return(4);
}

/* 0x000C0A50: +0x50 := the 16 bytes at the argument. eax = argument. ret 4. */
void leaves_glue_set_vec4_50(void)
{
    uint32_t src = guest_arg(0);
    copy_dwords(g_ecx + 0x50u, src, 4);
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_50_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x50u, 16); }

/* 0x0009B7A0: through the handle at +0x10 (when set): its object's +0x1C
 * child gets the argument at +0x2C. eax = the object, or 0 without a
 * handle. ret 4. */
void leaves_glue_handle_10_set_2c(void)
{
    uint32_t h = GUEST_U32(g_ecx + 0x10u);
    g_eax = h;
    if (h) {
        uint32_t obj = GUEST_U32(h);
        g_ecx = GUEST_U32(obj + 0x1Cu);
        g_edx = guest_arg(0);
        GUEST_U32(g_ecx + 0x2Cu) = g_edx;
        g_eax = obj;
    }
    guest_return(4);
}

int leaves_writes_handle_10_set_2c(GuestRange *out, int max)
{
    uint32_t h = GUEST_U32(g_ecx + 0x10u);
    if (!h)
        return 0;
    return leaves_add_range(out, max, 0, GUEST_U32(GUEST_U32(h) + 0x1Cu) + 0x2Cu, 4);
}

/* 0x000F8DC0: the top of a global stack of dwords whose count is its own
 * first slot (0x00285D60): slot[count], or 0 when empty. */
#define DWORD_STACK_VA 0x00285D60u

void leaves_glue_dword_stack_top(void)
{
    uint32_t n = GUEST_U32(DWORD_STACK_VA);
    g_eax = n ? GUEST_U32(DWORD_STACK_VA + n * 4u) : 0u;
    guest_return(0);
}

/* 0x00013D30: is the id (argument) one of six? Answer in al only; the rest
 * of eax is the id's. ret 4. */
void leaves_glue_is_one_of_six_ids(void)
{
    uint32_t id = guest_arg(0);
    int r = id == 0x5A5313A0u || id == 0x1975BCEDu || id == 0xB405C7B6u
         || id == 0x883240FCu || id == 0x38082939u || id == 0xA75FFAEBu;
    g_eax = (id & ~0xFFu) | (uint32_t)r;
    guest_return(4);
}

/* 0x000A7080: copy 12 bytes (argument) into this. eax = the third dword.
 * ret 4. */
void leaves_glue_copy_12(void)
{
    uint32_t src = guest_arg(0);
    copy_dwords(g_ecx, src, 3);
    g_edx = GUEST_U32(src + 4u);
    g_eax = GUEST_U32(src + 8u);
    guest_return(4);
}

int leaves_writes_ecx_12b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

/* 0x000B9700: *out (byte, argument 0) := value (argument 1) <= +0x08,
 * signed. eax = out. ret 8. */
void leaves_glue_le_field_8(void)
{
    uint32_t out = guest_arg(0);
    g_edx = GUEST_U32(g_ecx + 8u);
    *GUEST(uint8_t, out) = (int32_t)guest_arg(1) <= (int32_t)g_edx;
    g_eax = out;
    guest_return(8);
}

/* 0x000B97A0: look a key (argument) up in an open-addressing set of
 * nonzero dwords: slots at +0x00, mask (size - 1) at +0x08. Home slot
 * ((key >> 4) * 0x9E3779B1) & mask, linear probing to the first empty slot.
 * Returns the slot index, or mask + 1 when absent. ret 4. */
static uint32_t ptr_set_find(uint32_t self, uint32_t key)
{
    uint32_t slots = GUEST_U32(self), mask = GUEST_U32(self + 8u);
    uint32_t i = ((key >> 4) * 0x9E3779B1u) & mask, v;
    while ((v = GUEST_U32(slots + i * 4u)) != 0) {
        if (v == key)
            return i;
        i = (i + 1u) & mask;
    }
    return mask + 1u;
}

void leaves_glue_ptr_set_find(void)
{
    g_eax = ptr_set_find(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x000C80F0: this := the transpose of the 3x3 part of a 3x4 matrix
 * (argument; rows 16 bytes apart), w lanes zeroed. The diagonal goes first,
 * then the w lanes, then the off-diagonal pairs one store at a time -- an
 * in-place call (this == source) therefore mixes, kept. eax = source's
 * [1][2] (the last value moved). ret 4. */
void leaves_glue_mat34_transpose3(void)
{
    uint32_t s = guest_arg(0), d = g_ecx;
    static const uint8_t order[][2] = {        /* {dst offset, src offset} */
        { 0x00, 0x00 }, { 0x14, 0x14 }, { 0x28, 0x28 },
    };
    static const uint8_t pairs[][2] = {
        { 0x04, 0x10 }, { 0x10, 0x04 }, { 0x08, 0x20 }, { 0x20, 0x08 },
        { 0x18, 0x24 }, { 0x24, 0x18 },
    };
    uint32_t v = 0;
    for (unsigned i = 0; i < 3; i++)
        GUEST_U32(d + order[i][0]) = GUEST_U32(s + order[i][1]);
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x1Cu) = 0;
    GUEST_U32(d + 0x2Cu) = 0;
    for (unsigned i = 0; i < 6; i++) {
        v = GUEST_U32(s + pairs[i][1]);
        GUEST_U32(d + pairs[i][0]) = v;
        if (i == 4)
            g_edx = v;
    }
    g_eax = v;
    guest_return(4);
}

/* ------------------------------------------------------------ batch 6 */

/* 0x000F1800: flip a two-state phase: +0x30 := (+0x30 - 1) & 1, +0x34 := 0.
 * eax = the new phase. */
void leaves_glue_phase_flip(void)
{
    uint32_t p = (GUEST_U32(g_ecx + 0x30u) - 1u) & 1u;
    GUEST_U32(g_ecx + 0x30u) = p;
    GUEST_U32(g_ecx + 0x34u) = 0;
    g_eax = p;
    guest_return(0);
}

int leaves_writes_ecx_30_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x30u, 8); }

/* 0x00122CF0: is the signed 16-bit global at 0x002591AC >= 0? */
void leaves_glue_global_2591ac_nonneg(void)
{
    g_eax = *GUEST(int16_t, 0x002591ACu) >= 0;
    guest_return(0);
}

/* 0x000CCE70 / 0x000CCEC0: dequantize three signed 16-bit components (at
 * +0x02 or +0x08) into floats, times the scale at 0x00226178 (SSE single).
 * out = argument; eax = out. ret 4. */
#define DEQUANT_SCALE_VA 0x00226178u

static void dequant_s16x3(uint32_t self, uint32_t first, uint32_t out)
{
    float k = *GUEST(float, DEQUANT_SCALE_VA);
    for (uint32_t i = 0; i < 3; i++)
        *GUEST(float, out + 4u * i) = (float)*GUEST(int16_t, self + first + 2u * i) * k;
    g_edx = (uint32_t)(int32_t)*GUEST(int16_t, self + first + 2u);
    g_ecx = (uint32_t)(int32_t)*GUEST(int16_t, self + first + 4u);
}

void leaves_glue_dequant_s16x3_at_2(void)
{
    uint32_t out = guest_arg(0);
    dequant_s16x3(g_ecx, 2u, out);
    g_eax = out;
    guest_return(4);
}

void leaves_glue_dequant_s16x3_at_8(void)
{
    uint32_t out = guest_arg(0);
    dequant_s16x3(g_ecx, 8u, out);
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 12); }

/* 0x000D7900: out (ecx) = the 3x3 part of m (argument, rows 16 bytes
 * apart) transposed, times v (edx): out[j] = (m[2][j] v.z + m[1][j] v.y) +
 * v.x m[0][j], SSE single. v is re-read for each component after the
 * previous one is stored, so out == v mixes -- kept. eax = m. ret 4. */
void leaves_glue_mat3_transpose_mul(void)
{
    uint32_t m = guest_arg(0), out = g_ecx, v = g_edx;
    for (uint32_t j = 0; j < 3; j++) {
        const float *mf = GUEST(const float, m), *vf = GUEST(const float, v);
        float r = (mf[8 + j] * vf[2] + mf[4 + j] * vf[1]) + vf[0] * mf[j];
        *GUEST(float, out + 4u * j) = r;
    }
    g_eax = m;
    guest_return(4);
}

/* 0x000A6F70: initialise a 20-byte record: the three dwords at 0x00278BEC,
 * then 0 and -1. eax = this. */
void leaves_glue_init_from_278bec(void)
{
    uint32_t d = g_ecx;
    copy_dwords(d, 0x00278BECu, 3);
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 0xFFFFFFFFu;
    g_eax = d;
    g_ecx = GUEST_U32(0x00278BF4u);
    g_edx = GUEST_U32(0x00278BF0u);
    guest_return(0);
}

/* 0x000C0D40: write a 0x80-byte transform record into out (argument 2; the
 * first two arguments are unused): kind byte 2 at +0x00, +0x10/+0x20/+0x40
 * copied from this +0x40/+0x50/+0x70, +0x30 zero, and an identity 3x3 at
 * +0x50 (1.0 at +0x50, +0x64, +0x78; the rest zero); byte +0x0C := 1.
 * Bytes 1-11 are not touched. eax = out + 0x80 (the next record). ret 12. */
void leaves_glue_write_transform_record(void)
{
    uint32_t out = guest_arg(2);
    *GUEST(uint8_t, out) = 2;
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(out + 0x30u + 4u * i) = 0;
    copy_dwords(out + 0x40u, g_ecx + 0x70u, 4);
    copy_dwords(out + 0x20u, g_ecx + 0x50u, 4);
    copy_dwords(out + 0x10u, g_ecx + 0x40u, 4);
    for (uint32_t i = 0; i < 12; i++)
        GUEST_U32(out + 0x50u + 4u * i) = 0;
    GUEST_U32(out + 0x50u) = 0x3F800000u;
    GUEST_U32(out + 0x64u) = 0x3F800000u;
    GUEST_U32(out + 0x78u) = 0x3F800000u;
    *GUEST(uint8_t, out + 0x0Cu) = 1;
    g_ecx = 0x3F800000u;
    g_eax = out + 0x80u;
    guest_return(12);
}

int leaves_writes_arg2_80(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(2), 0x80); }

/* 0x00052010: is the id (argument) 0xF149B6B8 or 0x55546BF7? al only. */
void leaves_glue_is_one_of_two_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | (uint32_t)(id == 0xF149B6B8u || id == 0x55546BF7u);
    guest_return(4);
}

/* ------------------------------------------------------------ batch 7 */

/* A float moved through the x87 (fld then fstp): bit-exact, except that a
 * signalling NaN comes out quiet. The volatile keeps the compiler from
 * folding the round trip away. */
static float x87_float_copy(float f)
{
    volatile double d = f;
    return (float)d;
}

/* 0x000B0BF0: ramp the value at +0x28 by dt (argument): up toward 1.0 (the
 * constant at 0x00225C28) while the byte flag +0x2C is set, down toward 0.0
 * (0x00225C20) otherwise, clamped at that end. x87, rounded to the precision
 * control; NaN is stored as it is. eax: fnstsw's status word over the low
 * half (taken with the value pushed), the caller's upper half. ret 4. */
void leaves_glue_ramp_28(void)
{
    uint32_t self = g_ecx;
    double dt = *GUEST(float, g_esp + 4u), v;
    uint16_t cc, sw;
    int up = *GUEST(uint8_t, self + 0x2Cu) != 0;
    v = up ? x87_round(dt + *GUEST(float, self + 0x28u))
           : x87_round((double)*GUEST(float, self + 0x28u) - dt);
    g_fp_top = (g_fp_top + 7) & 7;
    g_fp_stack[g_fp_top] = v;
    cc = x87_compare(v, up ? CONST_225C28_F : CONST_225C20_F);
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    if (up && !(cc & (X87_C0 | X87_C3)))                    /* v > 1 */
        v = CONST_225C28_F;
    else if (!up && (cc & (X87_C0 | X87_C2)) == X87_C0)     /* v < 0 */
        v = CONST_225C20_F;
    *GUEST(float, self + 0x28u) = (float)v;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
}

int leaves_writes_ecx_28_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x28u, 4); }

/* 0x000B0D40: out (ecx) = lerp(a (edx), b (argument 0), t (argument 1)) on
 * three floats: (1 - t) a + t b per component, x87 rounded at every step.
 * All reads come before the stores; z is stored first. eax = out; ecx = z's
 * bits. ret 8. */
void leaves_glue_vec3_lerp(void)
{
    uint32_t out = g_ecx;
    const float *a = GUEST(const float, g_edx), *b = GUEST(const float, guest_arg(0));
    double t = *GUEST(float, g_esp + 8u), u = x87_round(CONST_225C28_F - t), r[3];
    float z;
    for (int i = 0; i < 3; i++)
        r[i] = x87_round(x87_round(u * a[i]) + x87_round(t * b[i]));
    z = (float)r[2];
    *GUEST(float, out + 8u) = z;
    *GUEST(float, out) = (float)r[0];
    *GUEST(float, out + 4u) = (float)r[1];
    g_eax = out;
    memcpy(&g_ecx, &z, 4);
    guest_return(8);
}

/* 0x0009D4B0: set a point (argument, 3 floats) at +0xB0, and derive +0x50 =
 * (x, y, z, 0) * s + origin, s = the float at +0xBC, origin the vector at
 * +0x40 (all four lanes, SSE single). y and z reach +0x50 through the x87
 * (see x87_float_copy). eax = s's bits. ret 4. */
void leaves_glue_set_point_scaled(void)
{
    uint32_t self = g_ecx, src = guest_arg(0);
    float v[4], s, *o = GUEST(float, self + 0x40u);
    copy_dwords(self + 0xB0u, src, 3);
    GUEST_U32(self + 0x50u) = GUEST_U32(self + 0xB0u);
    *GUEST(float, self + 0x54u) = x87_float_copy(*GUEST(float, self + 0xB4u));
    *GUEST(float, self + 0x58u) = x87_float_copy(*GUEST(float, self + 0xB8u));
    GUEST_U32(self + 0x5Cu) = 0;
    memcpy(&s, GUEST(float, self + 0xBCu), 4);
    memcpy(v, GUEST(float, self + 0x50u), sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] * s;
    memcpy(GUEST(float, self + 0x50u), v, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] + o[i];
    memcpy(GUEST(float, self + 0x50u), v, sizeof v);
    g_eax = GUEST_U32(self + 0xBCu);
    g_edx = GUEST_U32(self + 0xB0u);
    guest_return(4);
}

int leaves_writes_set_point_scaled(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x50u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xB0u, 12);
}

/* 0x0012B840: bit 1 of the byte at +0xB3, in al only. */
void leaves_glue_flag_b3_bit1(void)
{
    g_eax = (g_eax & ~0xFFu) | ((*GUEST(uint8_t, g_ecx + 0xB3u) >> 1) & 1u);
    guest_return(0);
}

/* 0x0004F4E0: is the id (argument) 0x38082939 or 0xA75FFAEB? al only. */
void leaves_glue_is_38082939_or_a75ffaeb(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | (uint32_t)(id == 0x38082939u || id == 0xA75FFAEBu);
    guest_return(4);
}

/* 0x0007E450: 1.0 when +0x240 is set, else 0.0 (the constants at 0x00225C28
 * and 0x00225C20), in ST0. eax = +0x240. */
void leaves_glue_flag_240_as_float(void)
{
    g_eax = GUEST_U32(g_ecx + 0x240u);
    guest_return(0);
    guest_return_st0(g_eax ? CONST_225C28_F : CONST_225C20_F);
}

/* 0x000F0940: apply an update record (argument): {object, enabled, flags,
 * position[3], vector[3]}. When enabled and flags bit 6 is set, the
 * object's +0x1C child gets the position at +0x14 and the vector at +0x30,
 * and bit 10 of the object's +0x2C is set; otherwise that bit is cleared.
 * eax = the object. ret 4. */
void leaves_glue_apply_update_record(void)
{
    uint32_t r = guest_arg(0);
    g_ecx = GUEST_U32(r + 4u);
    if (g_ecx && (*GUEST(uint8_t, r + 8u) & 0x40u)) {
        uint32_t c = GUEST_U32(GUEST_U32(r) + 0x1Cu);
        copy_dwords(c + 0x14u, r + 0x0Cu, 3);
        copy_dwords(c + 0x30u, r + 0x18u, 3);
        g_ecx = c;
        g_edx = GUEST_U32(r + 0x20u);
        g_eax = GUEST_U32(r);
        GUEST_U32(g_eax + 0x2Cu) |= 0x400u;
    } else {
        g_eax = GUEST_U32(r);
        GUEST_U32(g_eax + 0x2Cu) &= ~0x400u;
    }
    guest_return(4);
}

int leaves_writes_apply_update_record(GuestRange *out, int max)
{
    uint32_t r = guest_arg(0), obj = GUEST_U32(r);
    int n = leaves_add_range(out, max, 0, obj + 0x2Cu, 4);
    if (GUEST_U32(r + 4u) && (*GUEST(uint8_t, r + 8u) & 0x40u)) {
        uint32_t c = GUEST_U32(obj + 0x1Cu);
        n = leaves_add_range(out, max, n, c + 0x14u, 12);
        n = leaves_add_range(out, max, n, c + 0x30u, 12);
    }
    return n;
}

/* 0x000F3EC0: accumulate: +0x858 += rate (+0x38) * dt (argument), SSE
 * single. eax untouched. ret 4. */
void leaves_glue_accumulate_858(void)
{
    float *acc = GUEST(float, g_ecx + 0x858u);
    *acc = *GUEST(float, g_ecx + 0x38u) * *GUEST(float, g_esp + 4u) + *acc;
    guest_return(4);
}

int leaves_writes_ecx_858_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x858u, 4); }

/* ------------------------------------------------------------ batch 8 */

/* The "is this id one of these" routines (a chain of cmp/je ending in
 * sete al): the answer goes to al only, the rest of eax is the id's. */
static void glue_id_in_set(const uint32_t *ids, unsigned n)
{
    uint32_t id = guest_arg(0), hit = 0;
    for (unsigned i = 0; i < n && !hit; i++)
        hit = id == ids[i];
    g_eax = (id & ~0xFFu) | hit;
    guest_return(4);
}

/* 0x000A7420 */
void leaves_glue_is_53cdbfe2_or_a75ffaeb(void)
{
    static const uint32_t ids[] = { 0x53CDBFE2u, 0xA75FFAEBu };
    glue_id_in_set(ids, 2);
}

/* 0x000621E0 */
void leaves_glue_is_one_of_four_ids(void)
{
    static const uint32_t ids[] = { 0x92102CE7u, 0xB9AEDEAAu, 0x9537E8AFu, 0x1851F9D7u };
    glue_id_in_set(ids, 4);
}

/* 0x000154D0 */
void leaves_glue_is_one_of_six_ids_b(void)
{
    static const uint32_t ids[] = { 0xF300C189u, 0x1975BCEDu, 0xB405C7B6u, 0x883240FCu,
                                    0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 6);
}

/* 0x000AB640: set a target point when the weight w (argument 2) is above
 * the constant 0x00225C20 (x87; NaN is not above): byte +0x50 := that test;
 * when true, +0x44 := the point (argument 0, 3 floats) and its z is raised
 * by the constant at 0x002303EC (x87, rounded). Argument 1 is unused. eax =
 * 0, or the point's z bits as copied. ret 12. */
#define TARGET_Z_OFFSET_VA 0x002303ECu

void leaves_glue_set_target_if_weighted(void)
{
    uint32_t self = g_ecx, p = guest_arg(0);
    uint16_t cc = x87_compare(*GUEST(float, g_esp + 12u), CONST_225C20_F);
    int on = !(cc & (X87_C0 | X87_C3));
    *GUEST(uint8_t, self + 0x50u) = (uint8_t)on;
    g_eax = 0;
    if (on) {
        copy_dwords(self + 0x44u, p, 3);
        g_edx = GUEST_U32(p + 4u);
        g_eax = GUEST_U32(p + 8u);
        *GUEST(float, self + 0x4Cu) =
            (float)x87_round((double)*GUEST(float, self + 0x4Cu) + *GUEST(float, TARGET_Z_OFFSET_VA));
    }
    guest_return(12);
}

int leaves_writes_ecx_44_13(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x44u, 13); }

/* 0x0009D6B0: is anything active? True when either of the two objects at
 * +0x4C/+0x50 exists with its byte +0x34 set, or one of the 20-byte records
 * (array +0x1DC, count +0x1D4) has the id 0xBBB07510, 0xB89D2457 or
 * 0x92389A8B at its +8. Answer in al; the rest of eax is the last dword the
 * search loaded (an object pointer or a record id). */
static int any_active(uint32_t self, uint32_t *last)
{
    int32_t n;
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t p = GUEST_U32(self + 0x4Cu + 4u * i);
        *last = p;
        if (p && *GUEST(uint8_t, p + 0x34u))
            return 1;
    }
    n = (int32_t)GUEST_U32(self + 0x1D4u);
    for (int32_t j = 0; j < n; j++) {
        uint32_t id = GUEST_U32(GUEST_U32(self + 0x1DCu) + 8u + 0x14u * (uint32_t)j);
        *last = id;
        if (id == 0xBBB07510u || id == 0xB89D2457u || id == 0x92389A8Bu)
            return 1;
    }
    return 0;
}

void leaves_glue_any_active(void)
{
    uint32_t last = 0;
    int r = any_active(g_ecx, &last);
    g_eax = (last & ~0xFFu) | (uint32_t)r;
    guest_return(0);
}

/* 0x00082560: 1 when +0x30 equals +0x38, else 0 (neg/sbb/inc). */
void leaves_glue_field_30_eq_38(void)
{
    g_eax = GUEST_U32(g_ecx + 0x30u) == GUEST_U32(g_ecx + 0x38u);
    guest_return(0);
}

/* 0x000C2580: out (argument) := diag(1/sx, 1/sy, 1/sz) as a 3x4 matrix
 * (rows 16 bytes apart, the rest zero), s at +0xE0..+0xE8; x87 divisions,
 * rounded to the precision control. eax = out. ret 4. */
void leaves_glue_inverse_scale_matrix(void)
{
    uint32_t out = guest_arg(0);
    double ix = x87_round(CONST_225C28_F / (double)*GUEST(float, g_ecx + 0xE0u));
    double iy = x87_round(CONST_225C28_F / (double)*GUEST(float, g_ecx + 0xE4u));
    double iz = x87_round(CONST_225C28_F / (double)*GUEST(float, g_ecx + 0xE8u));
    float z = (float)iz;
    for (uint32_t i = 0; i < 12; i++)
        GUEST_U32(out + 4u * i) = 0;
    *GUEST(float, out) = (float)ix;
    *GUEST(float, out + 0x14u) = (float)iy;
    *GUEST(float, out + 0x28u) = z;
    memcpy(&g_ecx, &z, 4);
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_30(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 0x30); }

/* 0x000FF1E0: when this is live (byte +4), set float i (argument 0) of the
 * array at +0x1F8 of its 0x248-byte record (index at +0) to v (argument 1,
 * copied as bits) and mark the record dirty (byte +0x246 := 1). eax = the
 * record table, or (unchanged upper bytes, al = 0) when not live. ret 8. */
void leaves_glue_record_248_set_float(void)
{
    uint32_t self = g_ecx;
    uint8_t live = *GUEST(uint8_t, self + 4u);
    if (!live) {
        g_eax = g_eax & ~0xFFu;
    } else {
        uint32_t table = GUEST_U32(RECORD_248_TABLE), idx = GUEST_U32(self);
        g_edx = idx * 0x92u + guest_arg(0);
        GUEST_U32(table + g_edx * 4u + 0x1F8u) = guest_arg(1);
        g_ecx = GUEST_U32(self) * 0x248u;
        *GUEST(uint8_t, g_ecx + table + 0x246u) = 1;
        g_eax = table;
    }
    guest_return(8);
}

int leaves_writes_record_248_set_float(GuestRange *out, int max)
{
    uint32_t table = GUEST_U32(RECORD_248_TABLE), idx = GUEST_U32(g_ecx);
    int n;
    if (!*GUEST(uint8_t, g_ecx + 4u))
        return 0;
    n = leaves_add_range(out, max, 0, table + (idx * 0x92u + guest_arg(0)) * 4u + 0x1F8u, 4);
    return leaves_add_range(out, max, n, table + idx * 0x248u + 0x246u, 1);
}

/* ------------------------------------------------------------ batch 9 */

/* 0x000144C0: max(a, b) of two float arguments, x87: b when a < b, else a
 * (so a NaN in either position gives a). ST0; eax keeps its upper half
 * under fnstsw's status word. ret 8. */
void leaves_glue_float_max(void)
{
    float a = *GUEST(float, g_esp + 4u), b = *GUEST(float, g_esp + 8u);
    uint16_t cc = x87_compare(a, b);
    g_eax = (g_eax & 0xFFFF0000u) | x87_status_word();
    guest_return(8);
    guest_return_st0((cc & (X87_C0 | X87_C2)) == X87_C0 ? b : a);
}

/* 0x000606D0: copy 0x3C bytes (argument) into this; eax = this. ret 4. */
void leaves_glue_copy_3c(void)
{
    uint32_t src = guest_arg(0);
    copy_dwords(g_ecx, src, 15);
    g_eax = g_ecx;
    g_edx = GUEST_U32(src + 0x34u);
    g_ecx = GUEST_U32(src + 0x38u);
    guest_return(4);
}

int leaves_writes_ecx_3c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3C); }

/* 0x0004C990: 0 when the object at +0x90 exists and has the id 0x48C1B938,
 * else 1 (ecx the same). */
void leaves_glue_not_kind_90_48c1b938(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x90u);
    uint32_t hit = p && GUEST_U32(p) == 0x48C1B938u;
    g_eax = g_ecx = !hit;
    guest_return(0);
}

/* 0x000A4EA0: 1 when either byte +0x37 or +0x34 is set. */
void leaves_glue_flag_37_or_34(void)
{
    g_eax = (*GUEST(uint8_t, g_ecx + 0x37u) || *GUEST(uint8_t, g_ecx + 0x34u)) ? 1u : 0u;
    guest_return(0);
}

/* 0x000C2820: the vector at +0x100 += the argument (all four lanes, SSE
 * single), then its w := 1.0. eax = the argument. ret 4. */
void leaves_glue_add_vec4_100(void)
{
    uint32_t src = guest_arg(0);
    float *d = GUEST(float, g_ecx + 0x100u);
    const float *s = GUEST(const float, src);
    float r[4];
    for (int i = 0; i < 4; i++)
        r[i] = d[i] + s[i];
    memcpy(d, r, sizeof r);
    GUEST_U32(g_ecx + 0x10Cu) = 0x3F800000u;
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_100_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x100u, 16); }

/* 0x0012D8A0: is +0x08 > 0 (signed)? al only, over +0x08's other bytes. */
void leaves_glue_field_8_positive(void)
{
    uint32_t v = GUEST_U32(g_ecx + 8u);
    g_eax = (v & ~0xFFu) | (uint32_t)((int32_t)v > 0);
    guest_return(0);
}

/* 0x000FF1A0: the dword at +0x17C of this one's 0x248-byte record. */
void leaves_glue_record_248_field_17c(void)
{
    uint32_t table = GUEST_U32(RECORD_248_TABLE);
    g_eax = GUEST_U32(GUEST_U32(g_ecx) * 0x248u + table + 0x17Cu);
    g_ecx = table;
    guest_return(0);
}

/* 0x000E7080: append a six-dword command {0x593D6ED4, a, v.x, v.y, v.z,
 * sequence} to the dword array at +0xC8 (index +0xC4), sequence being the
 * counter at +0xE4; then index += 6 and the counter += 1. Every store
 * reloads index and array, and each source dword is read just before its
 * store (kept). eax = the sequence number used. ret 8. */
#define CMD_593D6ED4 0x593D6ED4u

static void cmd_store(uint32_t self, uint32_t slot, uint32_t v)
{
    GUEST_U32(GUEST_U32(self + 0xC8u) + GUEST_U32(self + 0xC4u) * 4u + 4u * slot) = v;
}

void leaves_glue_command_push6(void)
{
    uint32_t self = g_ecx, a = guest_arg(0), v = guest_arg(1), seq;
    cmd_store(self, 0, CMD_593D6ED4);
    cmd_store(self, 1, a);
    for (uint32_t i = 0; i < 3; i++)
        cmd_store(self, 2 + i, GUEST_U32(v + 4u * i));
    cmd_store(self, 5, GUEST_U32(self + 0xE4u));
    seq = GUEST_U32(self + 0xE4u) + 1u;
    GUEST_U32(self + 0xE4u) = seq;
    GUEST_U32(self + 0xC4u) = GUEST_U32(self + 0xC4u) + 6u;
    g_ecx = seq;
    g_eax = seq - 1u;
    guest_return(8);
}

int leaves_writes_command_push6(GuestRange *out, int max)
{
    uint32_t idx = GUEST_U32(g_ecx + 0xC4u);
    int n = leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 24);
    n = leaves_add_range(out, max, n, g_ecx + 0xC4u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xE4u, 4);
}

/* 0x00016950: like set_point_scaled (0x0009D4B0) with the point already in
 * place: s (argument) goes to +0xBC, then +0x50 = (point at +0xB0, 0) * s +
 * the vector at +0x40, y and z through the x87. eax = s's bits. ret 4. */
void leaves_glue_rescale_point(void)
{
    uint32_t self = g_ecx;
    float v[4], s, *o = GUEST(float, self + 0x40u);
    GUEST_U32(self + 0xBCu) = guest_arg(0);
    GUEST_U32(self + 0x50u) = GUEST_U32(self + 0xB0u);
    *GUEST(float, self + 0x54u) = x87_float_copy(*GUEST(float, self + 0xB4u));
    *GUEST(float, self + 0x58u) = x87_float_copy(*GUEST(float, self + 0xB8u));
    GUEST_U32(self + 0x5Cu) = 0;
    memcpy(&s, GUEST(float, self + 0xBCu), 4);
    memcpy(v, GUEST(float, self + 0x50u), sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] * s;
    memcpy(GUEST(float, self + 0x50u), v, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] + o[i];
    memcpy(GUEST(float, self + 0x50u), v, sizeof v);
    g_eax = GUEST_U32(self + 0xBCu);
    g_edx = GUEST_U32(self + 0xB0u);
    guest_return(4);
}

int leaves_writes_rescale_point(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x50u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xBCu, 4);
}

/* ------------------------------------------------------------ batch 10 */

/* 0x000A7460: when +0x84 is nonzero, out (argument) := the 3 dwords at
 * +0x50 and al = 1 over out's address; else eax = 0. ret 4. */
void leaves_glue_get_point_50_if_84(void)
{
    uint32_t out = guest_arg(0);
    if (GUEST_U32(g_ecx + 0x84u)) {
        copy_dwords(out, g_ecx + 0x50u, 3);
        g_edx = GUEST_U32(g_ecx + 0x54u);
        g_ecx = GUEST_U32(g_ecx + 0x58u);
        g_eax = (out & ~0xFFu) | 1u;
    } else {
        g_eax = 0;
    }
    guest_return(4);
}

/* 0x000E9060: flip the byte phase at +0x450 ((b - 1) & 1); al = the new
 * phase. */
void leaves_glue_phase_flip_450(void)
{
    uint8_t p = (uint8_t)((*GUEST(uint8_t, g_ecx + 0x450u) - 1u) & 1u);
    *GUEST(uint8_t, g_ecx + 0x450u) = p;
    g_eax = (g_eax & ~0xFFu) | p;
    guest_return(0);
}

int leaves_writes_ecx_450_1(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x450u, 1); }

/* 0x001049F0: set up frame timing. The frame time f is one of two constants
 * (0x002329CC when the global settings *0x00250E60 have +0x238 set, else
 * 0x00225E24) and goes to +0x04. +0x10 then gets, when the byte +0x303D is
 * set, min(dt, cap) with dt the argument and cap the constant at 0x002262F8
 * (x87: cap unless cap > dt, NaN gives cap); otherwise 1/f, times the count
 * at settings +0x27C when that is above 1 -- the count is stored over the
 * argument's stack slot first (kept). Finally the dword at +0x2C00 of the
 * object *0x002745B4 is zeroed; eax is left = that object. ret 4. */
#define SETTINGS_HOLDER  0x00250E60u
#define FRAME_TIME_A_VA  0x002329CCu
#define FRAME_TIME_B_VA  0x00225E24u
#define DT_CAP_VA        0x002262F8u
#define TIMING_SINK_HOLDER 0x002745B4u

void leaves_glue_frame_timing_setup(void)
{
    uint32_t self = g_ecx, g = GUEST_U32(SETTINGS_HOLDER);
    float f = *GUEST(float, GUEST_U32(g + 0x238u) ? FRAME_TIME_A_VA : FRAME_TIME_B_VA);
    double v;
    *GUEST(float, self + 4u) = f;
    if (*GUEST(uint8_t, self + 0x303Du)) {
        float cap = *GUEST(float, DT_CAP_VA), dt = *GUEST(float, g_esp + 4u);
        uint16_t cc = x87_compare(cap, dt);
        v = (cc & (X87_C0 | X87_C3)) ? cap : dt;
    } else {
        int32_t n = (int32_t)GUEST_U32(GUEST_U32(SETTINGS_HOLDER) + 0x27Cu);
        v = x87_round(CONST_225C28_F / (double)f);
        GUEST_U32(g_esp + 4u) = (uint32_t)n;
        if (n > 1)
            v = x87_round(v * (double)n);
        g_edx = GUEST_U32(SETTINGS_HOLDER);
    }
    *GUEST(float, self + 0x10u) = (float)v;
    g_eax = GUEST_U32(TIMING_SINK_HOLDER);
    GUEST_U32(g_eax + 0x2C00u) = 0;
    guest_return(4);
}

int leaves_writes_frame_timing_setup(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    return leaves_add_range(out, max, n, GUEST_U32(TIMING_SINK_HOLDER) + 0x2C00u, 4);
}

/* 0x00104C00: count down +0x3040 when nonzero; reaching 0 sets the byte
 * +0x303C. The argument is unused. eax = the counter as left. ret 4. */
void leaves_glue_countdown_3040(void)
{
    uint32_t c = GUEST_U32(g_ecx + 0x3040u);
    if (c) {
        c--;
        GUEST_U32(g_ecx + 0x3040u) = c;
        if (!c)
            *GUEST(uint8_t, g_ecx + 0x303Cu) = 1;
    }
    g_eax = c;
    guest_return(4);
}

int leaves_writes_ecx_303c_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x303Cu, 8); }

/* 0x00122CE0: is the global at 0x00286804 > 0 (signed)? */
void leaves_glue_global_286804_positive(void)
{
    g_ecx = GUEST_U32(0x00286804u);
    g_eax = (int32_t)g_ecx > 0;
    guest_return(0);
}

/* 0x000F4810: move two point pairs toward each other: for the floats at
 * +0x10/+0x14 (paired with +0x00/+0x04) and +0x30/+0x34 (with +0x20/+0x24),
 * q := (q - p) t + q, t the argument (SSE single). eax = the record
 * (argument 0). ret 8. */
void leaves_glue_extrapolate_pairs(void)
{
    static const uint8_t q_off[] = { 0x10, 0x14, 0x30, 0x34 };
    uint32_t r = guest_arg(0);
    float t = *GUEST(float, g_esp + 8u);
    for (unsigned i = 0; i < 4; i++) {
        float *q = GUEST(float, r + q_off[i]), p = *GUEST(float, r + q_off[i] - 0x10u);
        *q = (*q - p) * t + *q;
    }
    g_eax = r;
    guest_return(8);
}

int leaves_writes_extrapolate_pairs(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(0) + 0x10u, 8);
    return leaves_add_range(out, max, n, guest_arg(0) + 0x30u, 8);
}

/* 0x00022230: subtract the argument from the three global floats at
 * 0x00245660 (x87, rounded). eax untouched. ret 4. */
#define GLOBAL_TIMERS_VA 0x00245660u

void leaves_glue_global_timers_sub(void)
{
    double d = *GUEST(float, g_esp + 4u);
    for (uint32_t i = 0; i < 3; i++) {
        float *t = GUEST(float, GLOBAL_TIMERS_VA + 4u * i);
        *t = (float)x87_round((double)*t - d);
    }
    guest_return(4);
}

int leaves_writes_global_timers(GuestRange *out, int max) { return leaves_add_range(out, max, 0, GLOBAL_TIMERS_VA, 12); }

/* 0x00037C60: +0x04 += the argument (x87, rounded). eax untouched. ret 4. */
void leaves_glue_add_float_4(void)
{
    float *v = GUEST(float, g_ecx + 4u);
    *v = (float)x87_round((double)*GUEST(float, g_esp + 4u) + *v);
    guest_return(4);
}

int leaves_writes_ecx_4_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 4u, 4); }

/* 0x0007E620: bit 2 of the flags (+0x08) of the object at +0x1C of the
 * block at (+0x130) + 0x30; 0 when there is none. */
void leaves_glue_flag_130_bit2(void)
{
    uint32_t q = GUEST_U32(GUEST_U32(g_ecx + 0x130u) + 0x30u + 0x1Cu);
    g_eax = q ? (GUEST_U32(q + 8u) >> 2) & 1u : 0u;
    guest_return(0);
}

/* ------------------------------------------------------------ batch 11 */

/* 0x0007E650: bit 0 of the flags (+0x08) of the object at +0x1C of the
 * block at (+0x130) + 0x30; 0 when there is none. */
void leaves_glue_flag_130_bit0(void)
{
    uint32_t q = GUEST_U32(GUEST_U32(g_ecx + 0x130u) + 0x30u + 0x1Cu);
    g_eax = q ? GUEST_U32(q + 8u) & 1u : 0u;
    guest_return(0);
}

/* 0x00086D60: mark dirty: unless the owner (+0x00) already has bit 5 of
 * its +0x2C, set it there and bit 3 of this one's +0x4C; then set bit 5 of
 * +0x2C on every child in the array at +0x20 (count +0x18, reloaded each
 * step), and clear the byte +0x64. eax = the children counted. */
static uint32_t mark_dirty_tree(uint32_t self)
{
    uint32_t owner = GUEST_U32(self), i = 0;
    if (!((GUEST_U32(owner + 0x2Cu) >> 5) & 1u)) {
        GUEST_U32(owner + 0x2Cu) |= 0x20u;
        GUEST_U32(self + 0x4Cu) |= 8u;
    }
    for (i = 0; (int32_t)i < (int32_t)GUEST_U32(self + 0x18u); i++)
        GUEST_U32(GUEST_U32(GUEST_U32(self + 0x20u) + 4u * i) + 0x2Cu) |= 0x20u;
    *GUEST(uint8_t, self + 0x64u) = 0;
    return i;
}

void leaves_glue_mark_dirty_tree(void)
{
    g_eax = mark_dirty_tree(g_ecx);
    g_edx = GUEST_U32(g_ecx + 0x18u);
    guest_return(0);
}

int leaves_writes_mark_dirty_tree(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(g_ecx + 0x18u);
    int k;
    if (n > 3)
        return -1;
    k = leaves_add_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4);
    k = leaves_add_range(out, max, k, g_ecx + 0x4Cu, 0x19);          /* +0x4C .. +0x64 */
    for (int32_t i = 0; i < n; i++)
        k = leaves_add_range(out, max, k, GUEST_U32(GUEST_U32(g_ecx + 0x20u) + 4u * (uint32_t)i) + 0x2Cu, 4);
    return k;
}

/* 0x0009D320: grow a value toward a limit while it is below it and the
 * hold flag (+0x10) is clear: value (+0x08) := clamp(dt * rate (+0x04) +
 * value, lo, limit (+0x0C)), lo the constant 0x00225C20 (at or below lo, or
 * NaN, gives lo; above the limit gives the limit). The limit is stored over
 * dt's stack slot first (kept). x87, rounded. "Below" is an x87 compare:
 * NaN counts. eax: the caller's upper half under the first status word;
 * the hold flag when that stops it; else the limit's bits under the last
 * status word (taken with the value pushed). ret 4. */
void leaves_glue_grow_to_limit(void)
{
    uint32_t self = g_ecx;
    uint16_t cc = x87_compare(*GUEST(float, self + 8u), *GUEST(float, self + 0x0Cu));
    g_eax = (g_eax & 0xFFFF0000u) | x87_status_word();
    if ((cc & X87_C0) && (g_eax = GUEST_U32(self + 0x10u), !g_eax)) {
        double dt = *GUEST(float, g_esp + 4u), v;
        uint32_t lim_bits = GUEST_U32(self + 0x0Cu);
        float lim;
        uint16_t sw;
        v = x87_round(x87_round(dt * *GUEST(float, self + 4u)) + *GUEST(float, self + 8u));
        GUEST_U32(g_esp + 4u) = lim_bits;
        memcpy(&lim, &lim_bits, 4);
        if ((x87_compare(CONST_225C20_F, v) & (X87_C0 | X87_C2)) != X87_C0)
            v = CONST_225C20_F;
        g_fp_top = (g_fp_top + 7) & 7;
        g_fp_stack[g_fp_top] = v;
        cc = x87_compare(v, lim);
        sw = x87_status_word();
        g_fp_top = (g_fp_top + 1) & 7;
        if (!(cc & (X87_C0 | X87_C3)))
            v = lim;
        *GUEST(float, self + 8u) = (float)v;
        g_eax = (lim_bits & 0xFFFF0000u) | sw;
    }
    guest_return(4);
}

int leaves_writes_ecx_8_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 4); }

/* 0x000D3CC0: clear a pending flag: when bit 1 of the byte +0x80 is set,
 * clear it, and on the object at +0x04 (if any) clear bit 8 and set bit 2
 * of the word +0x46. al = the flag byte as read (then as written); eax =
 * the new word when the object was updated. */
void leaves_glue_clear_pending_80(void)
{
    uint8_t b = *GUEST(uint8_t, g_ecx + 0x80u);
    g_eax = (g_eax & ~0xFFu) | b;
    if (b & 2u) {
        uint32_t c;
        b &= 0xFDu;
        g_eax = (g_eax & ~0xFFu) | b;
        *GUEST(uint8_t, g_ecx + 0x80u) = b;
        c = GUEST_U32(g_ecx + 4u);
        g_ecx = c;
        if (c) {
            g_eax = ((uint32_t)*GUEST(uint16_t, c + 0x46u) & 0xFEFFu) | 4u;
            *GUEST(uint16_t, c + 0x46u) = (uint16_t)g_eax;
        }
    }
    guest_return(0);
}

int leaves_writes_clear_pending_80(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x80u, 1);
    if (GUEST_U32(g_ecx + 4u))
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u) + 0x46u, 2);
    return n;
}

/* 0x001115C0: the object (ecx) itself if it has the type id 0xF4934FF7 at
 * +0x04, else 0 (also 0 for null) -- a checked downcast. */
void leaves_glue_as_type_f4934ff7(void)
{
    g_eax = (g_ecx && GUEST_U32(g_ecx + 4u) == 0xF4934FF7u) ? g_ecx : 0u;
    guest_return(0);
}

/* 0x0009DDF0: in the list at +0x10 (circular, through a sentinel; payload
 * at node +0x08) find the entry whose +0x3C is the key (argument). Returns
 * the entry or 0. ret 4. */
void leaves_glue_list_10_find_3c(void)
{
    uint32_t head = g_ecx + 0x10u, key = guest_arg(0), r = 0;
    for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n)) {
        uint32_t e = GUEST_U32(n + 8u);
        if (GUEST_U32(e + 0x3Cu) == key) {
            r = e;
            break;
        }
    }
    g_edx = head;
    g_eax = r;
    guest_return(4);
}

/* 0x0004C3F0 / 0x0004C450: for objects of certain kinds (id of +0x90), set
 * a float of the +0x260 object to k * v (v the argument; x87, rounded), k =
 * the constant at 0x002262E8 when a byte of the +0x3C object's +0x12C block
 * is set, else 1.0. eax = that block, or the id when the kind does not
 * match. ret 4. */
#define SCALE_ALT_VA 0x002262E8u

static void scale_by_kind(const uint32_t *ids, unsigned nids, uint32_t flag_off, uint32_t dst_off)
{
    uint32_t self = g_ecx, id = GUEST_U32(GUEST_U32(self + 0x90u)), hit = 0;
    for (unsigned i = 0; i < nids; i++)
        hit |= id == ids[i];
    g_eax = id;
    if (hit) {
        uint32_t blk = GUEST_U32(GUEST_U32(self + 0x3Cu) + 0x12Cu);
        float k = *GUEST(uint8_t, blk + flag_off) ? *GUEST(float, SCALE_ALT_VA) : CONST_225C28_F;
        g_ecx = GUEST_U32(self + 0x260u);
        *GUEST(float, g_ecx + dst_off) = (float)x87_round((double)k * *GUEST(float, g_esp + 4u));
        g_eax = blk;
    }
    guest_return(4);
}

void leaves_glue_scale_by_kind_10(void)
{
    static const uint32_t ids[] = { 0x40FA971Au, 0xD752CEF6u };
    scale_by_kind(ids, 2, 0x50u, 0x10u);
}

void leaves_glue_scale_by_kind_0c(void)
{
    static const uint32_t ids[] = { 0x40FA971Au, 0x3CF925FCu, 0xD752CEF6u };
    scale_by_kind(ids, 3, 0x51u, 0x0Cu);
}

int leaves_writes_scale_by_kind(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x260u) + 0x0Cu, 8);
}

/* 0x0005A600: float entry (index + 1) of the 24-byte table that starts at
 * the object *0x00248090, index at its +0x4D8. ST0. */
void leaves_glue_table_248090_next_float(void)
{
    uint32_t g = GUEST_U32(0x00248090u);
    uint32_t k = (GUEST_U32(g + 0x4D8u) + 1u) * 3u;
    g_ecx = g;
    g_eax = k;
    guest_return(0);
    guest_return_st0(*GUEST(float, g + k * 8u));
}

/* ------------------------------------------------------------ batch 12 */

/* 0x0006BD30: the object at +0x3C of *0x0024883C when its +0x04 child has
 * the byte +0xC8 set, else 0. */
void leaves_glue_active_object_3c(void)
{
    uint32_t o = GUEST_U32(GUEST_U32(0x0024883Cu) + 0x3Cu);
    if (o) {
        g_ecx = GUEST_U32(o + 4u);
        if (!*GUEST(uint8_t, g_ecx + 0xC8u))
            o = 0;
    }
    g_eax = o;
    guest_return(0);
}

/* 0x000817D0: the first dword of the object at +0x4C of the +0x130 block. */
void leaves_glue_block_130_4c_first(void)
{
    g_ecx = GUEST_U32(GUEST_U32(g_ecx + 0x130u) + 0x4Cu);
    g_eax = GUEST_U32(g_ecx);
    guest_return(0);
}

/* 0x000FF160: float entry i (argument) of a 20-byte table at +0x10 of this
 * one's 0x248-byte record. ST0; eax = i. ret 4. */
void leaves_glue_record_248_float_10(void)
{
    uint32_t i = guest_arg(0);
    uint32_t rec = GUEST_U32(g_ecx) * 0x248u + GUEST_U32(RECORD_248_TABLE);
    g_eax = i;
    g_edx = i * 5u;
    g_ecx = rec;
    guest_return(4);
    guest_return_st0(*GUEST(float, rec + i * 20u + 0x10u));
}

/* 0x00012060: &this->+0xBC, or 0 for null. */
void leaves_glue_addr_bc_or_null(void)
{
    g_eax = g_ecx ? g_ecx + 0xBCu : 0u;
    guest_return(0);
}

/* 0x0001A840: the first dword of the object at +0x20, or 0. */
void leaves_glue_field_20_first(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x20u);
    g_eax = p ? GUEST_U32(p) : 0u;
    guest_return(0);
}

/* The global block *0x00286768 holds two bump arenas: one at +0x14 with
 * 0x2000 bytes of data and its fill level after them (+0x2014), one at
 * +0x2028 with 0x1000 bytes and its level at +0x3028. An allocation stores
 * its size in a dword, then returns the space after it. No bounds check. */
#define BLOCK_HOLDER 0x00286768u

/* 0x00111460: offset of a pointer (ecx) within the first arena. */
void leaves_glue_arena_offset(void)
{
    g_eax = g_ecx - GUEST_U32(BLOCK_HOLDER) - 0x14u;
    guest_return(0);
}

static uint32_t arena_alloc(uint32_t base, uint32_t level_off, uint32_t size)
{
    uint32_t p = base + GUEST_U32(base + level_off);
    GUEST_U32(p) = size;
    GUEST_U32(base + level_off) = GUEST_U32(base + level_off) + size + 4u;
    g_ecx = size + 4u;
    g_edx = p;
    return p + 4u;
}

/* 0x00111470: allocate ecx bytes from the first arena. */
void leaves_glue_arena_alloc_a(void)
{
    g_eax = arena_alloc(GUEST_U32(BLOCK_HOLDER) + 0x14u, 0x2000u, g_ecx);
    guest_return(0);
}

/* 0x001114D0: allocate ecx bytes from the second arena. */
void leaves_glue_arena_alloc_b(void)
{
    g_eax = arena_alloc(GUEST_U32(BLOCK_HOLDER) + 0x2028u, 0x1000u, g_ecx);
    guest_return(0);
}

static int writes_arena_alloc(GuestRange *out, int max, uint32_t base, uint32_t level_off)
{
    int n = leaves_add_range(out, max, 0, base + GUEST_U32(base + level_off), 4);
    return leaves_add_range(out, max, n, base + level_off, 4);
}

int leaves_writes_arena_alloc_a(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, GUEST_U32(BLOCK_HOLDER) + 0x14u, 0x2000u);
}

int leaves_writes_arena_alloc_b(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, GUEST_U32(BLOCK_HOLDER) + 0x2028u, 0x1000u);
}

/* 0x000F8870: out (argument) := two dwords: the owner's (+0x08) +0x68/+0x6C
 * when bit 0 of +0x5C is set and there is an owner, else the global limits
 * at 0x00285D50/54. eax = the second dword, or out. ret 4. */
void leaves_glue_get_extent(void)
{
    uint32_t out = guest_arg(0), o = GUEST_U32(g_ecx + 8u);
    if ((*GUEST(uint8_t, g_ecx + 0x5Cu) & 1u) && o) {
        g_edx = GUEST_U32(o + 0x68u);
        GUEST_U32(out) = g_edx;
        g_eax = GUEST_U32(o + 0x6Cu);
        GUEST_U32(out + 4u) = g_eax;
        g_ecx = out;
    } else {
        GUEST_U32(out) = GUEST_U32(LIMIT_X_VA);
        GUEST_U32(out + 4u) = GUEST_U32(LIMIT_Y_VA);
        g_eax = out;
    }
    guest_return(4);
}

int leaves_writes_arg0_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 8); }

/* ------------------------------------------------------------ batch 13 */

/* 0x000F88B0: out (argument) := the owner's (+0x08) +0x78/+0x7C when bit 0
 * of +0x5C is set and there is an owner, else (0.0, 0.0). eax = the second
 * dword, or out. ret 4. */
void leaves_glue_get_extent_78(void)
{
    uint32_t out = guest_arg(0), o = GUEST_U32(g_ecx + 8u);
    if ((*GUEST(uint8_t, g_ecx + 0x5Cu) & 1u) && o) {
        g_edx = GUEST_U32(o + 0x78u);
        GUEST_U32(out) = g_edx;
        g_eax = GUEST_U32(o + 0x7Cu);
        GUEST_U32(out + 4u) = g_eax;
        g_ecx = out;
    } else {
        GUEST_U32(out) = 0;
        GUEST_U32(out + 4u) = 0;
        g_eax = out;
    }
    guest_return(4);
}

/* 0x000E5A40: set a 2D scale in a 3x4 matrix's upper rows: with bit 23 of
 * +0x7C, sx and sy from the argument (2 dwords); otherwise both 1.0 (the
 * constant at 0x00225C28). Writes +0x20 = sx, +0x34 = sy, and zero at
 * +0x24, +0x2C, +0x30, +0x3C (+0x28 and +0x38 untouched). eax = sy's bits
 * on the first path, untouched on the second. ret 4. */
void leaves_glue_set_scale_2d(void)
{
    uint32_t self = g_ecx, sx, sy;
    if (GUEST_U32(self + 0x7Cu) & 0x800000u) {
        uint32_t a = guest_arg(0);
        sx = GUEST_U32(a);
        sy = GUEST_U32(a + 4u);
        g_edx = sx;
        g_eax = sy;
    } else {
        sx = sy = GUEST_U32(CONST_ONE_VA);
    }
    GUEST_U32(self + 0x20u) = sx;
    GUEST_U32(self + 0x24u) = 0;
    GUEST_U32(self + 0x2Cu) = 0;
    GUEST_U32(self + 0x30u) = 0;
    GUEST_U32(self + 0x34u) = sy;
    GUEST_U32(self + 0x3Cu) = 0;
    guest_return(4);
}

int leaves_writes_ecx_20_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x20u, 0x20); }

/* 0x00110270: insert into an open-addressing map {mask +0x00, entries +0x04
 * (8-byte {key, value}), slot flags +0x08 (dwords: nonzero = free), count
 * +0x0C}. Probe linearly from key & mask to the first free slot (no full
 * check), mark it used, count it, and fill the entry with the key (argument
 * 1 points to it) and the value (argument 2). *out (argument 0) = the entry,
 * or 0 if the entry address is null. eax = out. ret 12. */
static uint32_t map_probe_free(uint32_t map, uint32_t key)
{
    uint32_t mask = GUEST_U32(map), flags = GUEST_U32(map + 8u), h = key & mask;
    while (GUEST_U32(flags + h * 4u) == 0)
        h = (h + 1u) & mask;
    return h;
}

void leaves_glue_map_insert(void)
{
    uint32_t map = g_ecx, out = guest_arg(0), keyp = guest_arg(1);
    uint32_t h = map_probe_free(map, GUEST_U32(keyp)), e;
    GUEST_U32(map + 0x0Cu) = GUEST_U32(map + 0x0Cu) + 1u;
    GUEST_U32(GUEST_U32(map + 8u) + h * 4u) = 0;
    e = GUEST_U32(map + 4u) + h * 8u;
    if (e) {
        g_edx = GUEST_U32(keyp);
        GUEST_U32(e + 4u) = guest_arg(2);
        GUEST_U32(e) = g_edx;
    }
    GUEST_U32(out) = e;
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int leaves_writes_map_insert(GuestRange *out, int max)
{
    uint32_t map = g_ecx, h = map_probe_free(map, GUEST_U32(guest_arg(1)));
    int n = leaves_add_range(out, max, 0, map + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, GUEST_U32(map + 8u) + h * 4u, 4);
    n = leaves_add_range(out, max, n, GUEST_U32(map + 4u) + h * 8u, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000DB950: is the value (argument) among the four dwords at +0xBE8, a
 * -1 ending the list early? Answer in al; the rest of eax is the last dword
 * read. ret 4. */
void leaves_glue_in_list4_be8(void)
{
    uint32_t key = guest_arg(0), v = g_eax, hit = 0;
    for (uint32_t i = 0; i < 4; i++) {
        v = GUEST_U32(g_ecx + 0xBE8u + 4u * i);
        if (v == key) { hit = 1; break; }
        if (v == 0xFFFFFFFFu) break;
    }
    g_eax = (v & ~0xFFu) | hit;
    guest_return(4);
}

/* 0x000B9BC0: memcpy(dst, src, n), cdecl: n / 4 dwords forward, then the
 * n % 4 bytes. eax = n. */
void leaves_glue_memcpy_cdecl(void)
{
    uint32_t dst = guest_arg(0), src = guest_arg(1), n = guest_arg(2);
    for (uint32_t i = 0; i < n / 4u; i++, dst += 4u, src += 4u)
        GUEST_U32(dst) = GUEST_U32(src);
    for (uint32_t i = 0; i < (n & 3u); i++)
        *GUEST(uint8_t, dst + i) = *GUEST(uint8_t, src + i);
    g_eax = n;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_memcpy_cdecl(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(0), n);
}

/* 0x000D2A00: is +0x08 nonzero? */
void leaves_glue_nonzero_08(void)
{
    g_edx = GUEST_U32(g_ecx + 8u);
    g_eax = g_edx != 0;
    guest_return(0);
}

/* 0x000D99A0: take n bytes (argument 0) from a span [lo +0x08, hi +0x0C):
 * from the bottom when the byte argument 1 is set (returns the old lo),
 * else from the top (returns the new hi). 0 when n exceeds hi - lo. ret 8. */
void leaves_glue_span_take(void)
{
    uint32_t self = g_ecx, n = guest_arg(0);
    uint32_t lo = GUEST_U32(self + 8u), hi = GUEST_U32(self + 0x0Cu);
    if (n > hi - lo) {
        g_eax = 0;
        g_edx = hi;
    } else if (*GUEST(uint8_t, g_esp + 8u)) {
        g_edx = lo + n;
        GUEST_U32(self + 8u) = g_edx;
        g_eax = lo;
    } else {
        g_eax = hi - n;
        GUEST_U32(self + 0x0Cu) = g_eax;
        g_edx = hi;
    }
    guest_return(8);
}

/* 0x000D81A0: (+0x30) - (+0x2C) of the object *0x00250A9C. */
void leaves_glue_global_250a9c_span(void)
{
    g_ecx = GUEST_U32(0x00250A9Cu);
    g_eax = GUEST_U32(g_ecx + 0x30u) - GUEST_U32(g_ecx + 0x2Cu);
    guest_return(0);
}

/* 0x00016890: this (16 bytes) := (x, 0, 0, 0), x the argument's bits.
 * eax = this. ret 4. */
void leaves_glue_set_x_only(void)
{
    uint32_t x = guest_arg(0);
    GUEST_U32(g_ecx) = x;
    GUEST_U32(g_ecx + 4u) = 0;
    GUEST_U32(g_ecx + 8u) = 0;
    GUEST_U32(g_ecx + 12u) = 0;
    g_eax = g_ecx;
    g_ecx = x;
    guest_return(4);
}

int leaves_writes_ecx_8_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 8); }

/* ------------------------------------------------------------ batch 14 */

/* 0x00181250: *out (byte, argument) := +0x0C != +0x10 + 1. eax = out. */
void leaves_glue_not_next_index(void)
{
    uint32_t out = guest_arg(0);
    uint8_t r = GUEST_U32(g_ecx + 0x0Cu) != GUEST_U32(g_ecx + 0x10u) + 1u;
    *GUEST(uint8_t, out) = r;
    g_edx = GUEST_U32(g_ecx + 0x0Cu);
    g_ecx = (g_ecx & ~0xFFu) | r;
    g_eax = out;
    guest_return(4);
}

/* 0x000667E0 */
void leaves_glue_is_one_of_three_ids(void)
{
    static const uint32_t ids[] = { 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 3);
}

/* 0x000FD780: the top of the counted dword stack at 0x00285DD0 (its count
 * in slot 0), or 0 when empty. */
void leaves_glue_dword_stack_dd0_top(void)
{
    uint32_t n = GUEST_U32(0x00285DD0u);
    g_eax = n ? GUEST_U32(0x00285DD0u + n * 4u) : 0u;
    guest_return(0);
}

/* 0x000F8110: read n bits (argument) from a bit stream {byte pointer +0x00,
 * mask byte +0x04}, least significant first. A zero mask means "next
 * byte": the pointer advances and the mask restarts at 1. Returns them as
 * an integer, first bit lowest. ret 4. */
static uint32_t bitstream_read(uint32_t s, uint32_t n)
{
    uint32_t r = 0, w = 1;
    for (; n; n--, w <<= 1) {
        uint8_t m;
        if (!*GUEST(uint8_t, s + 4u)) {
            GUEST_U32(s) = GUEST_U32(s) + 1u;
            *GUEST(uint8_t, s + 4u) = 1;
        }
        m = *GUEST(uint8_t, s + 4u);
        *GUEST(uint8_t, s + 4u) = (uint8_t)(m << 1);
        if (*GUEST(uint8_t, GUEST_U32(s)) & m)
            r |= w;
    }
    return r;
}

void leaves_glue_bitstream_read(void)
{
    g_eax = bitstream_read(g_ecx, guest_arg(0));
    guest_return(4);
}

int leaves_writes_ecx_5(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 5); }

/* 0x000B8080: zero the 16 bytes at argument 1 (argument 0 unused). eax =
 * argument 1. ret 8. */
void leaves_glue_zero16_arg1(void)
{
    uint32_t p = guest_arg(1);
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(p + 4u * i) = 0;
    g_eax = p;
    guest_return(8);
}

int leaves_writes_arg1_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 16); }

/* 0x000B80A0: zero count (argument 1) 16-byte vectors at dst (argument 2;
 * argument 0 unused): the first by a store, the rest by a dword copy from
 * 16 bytes behind (rep movsd, (count - 1) * 4 dwords, the count masked to
 * 28 bits as the original shifts it). eax untouched. ret 12. */
void leaves_glue_zero_vectors(void)
{
    int32_t c = (int32_t)guest_arg(1) - 1;
    uint32_t dst = guest_arg(2);
    g_ecx = (uint32_t)c;
    if (c >= 0) {
        uint32_t n = ((uint32_t)c & 0x0FFFFFFFu) << 2;
        for (uint32_t i = 0; i < 4; i++)
            GUEST_U32(dst + 4u * i) = 0;
        for (uint32_t i = 0; i < n; i++)
            GUEST_U32(dst + 16u + 4u * i) = GUEST_U32(dst + 4u * i);
        g_ecx = 0;
    }
    guest_return(12);
}

int leaves_writes_zero_vectors(GuestRange *out, int max)
{
    int32_t c = (int32_t)guest_arg(1);
    if (c <= 0)
        return 0;
    if (c > 7 * 32)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(2), (uint32_t)c * 16u);
}

/* 0x000B80D0: zero the 16 bytes at the argument. eax = it. ret 4. */
void leaves_glue_zero16(void)
{
    uint32_t p = guest_arg(0);
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(p + 4u * i) = 0;
    g_eax = p;
    guest_return(4);
}

int leaves_writes_arg0_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 16); }

/* 0x000DE520: activate a node (argument). Its state is bits 1-5 of the
 * word +0x12. State 0: link its list entry (node + this->+0x64, three
 * dwords {next, prev, node}) at the tail of the list whose sentinel is at
 * +0x58 (count +0x68) -- the entry's own fields are skipped when its
 * address is 0 -- then set the state bits to 2 (word & 0xFFC5 | 4; eax =
 * the new word). States 0 and 2 then stamp the node's +0x18 with this
 * one's +0x28 (eax = 0 for state 2). Other states: nothing, eax = state - 2.
 * ret 4. */
void leaves_glue_node_activate(void)
{
    uint32_t self = g_ecx, node = guest_arg(0);
    uint32_t k = ((uint32_t)*GUEST(uint8_t, node + 0x12u) >> 1) & 0x1Fu;
    if (k == 0) {
        uint32_t e = GUEST_U32(self + 0x64u) + node;
        uint32_t tail = GUEST_U32(self + 0x5Cu), head = self + 0x58u;
        if (e) {
            GUEST_U32(e) = head;
            GUEST_U32(e + 4u) = tail;
            GUEST_U32(e + 8u) = node;
        }
        GUEST_U32(head + 4u) = e;
        GUEST_U32(tail) = e;
        GUEST_U32(head + 0x10u) = GUEST_U32(head + 0x10u) + 1u;
        g_eax = ((uint32_t)*GUEST(uint16_t, node + 0x12u) & 0xFFC5u) | 4u;
        *GUEST(uint16_t, node + 0x12u) = (uint16_t)g_eax;
        g_edx = head;
    } else if (k == 2) {
        g_eax = 0;
    } else {
        g_eax = k - 2u;
        guest_return(4);
        return;
    }
    g_ecx = GUEST_U32(self + 0x28u);
    GUEST_U32(node + 0x18u) = g_ecx;
    guest_return(4);
}

int leaves_writes_node_activate(GuestRange *out, int max)
{
    uint32_t node = guest_arg(0), k = ((uint32_t)*GUEST(uint8_t, node + 0x12u) >> 1) & 0x1Fu;
    int n;
    if (k != 0 && k != 2)
        return 0;
    n = leaves_add_range(out, max, 0, node + 0x12u, 10);         /* +0x12 .. +0x1B */
    if (k == 0) {
        uint32_t e = GUEST_U32(g_ecx + 0x64u) + node;
        if (e)
            n = leaves_add_range(out, max, n, e, 12);
        n = leaves_add_range(out, max, n, g_ecx + 0x5Cu, 0x10);  /* +0x5C .. +0x6B */
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x5Cu), 4);
    }
    return n;
}

/* ------------------------------------------------------------ batch 15 */

/* 0x000CB880: erase [first, last) (arguments, element addresses) from an
 * array of 16-bit values {count +0x00, data +0x08}: move the tail down one
 * word at a time (data reloaded every step), count -= removed. The element
 * counts come from byte differences shifted right arithmetically, as the
 * original computes them. eax = the new count. ret 8. */
static uint32_t u16_array_erase(uint32_t self, uint32_t first, uint32_t last)
{
    uint32_t data = GUEST_U32(self + 8u);
    int32_t n = (int32_t)(GUEST_U32(self) * 2u - last + data) >> 1;
    int32_t removed = (int32_t)(last - first) >> 1;
    int32_t idx = (int32_t)(first - data) >> 1;
    uint32_t dst = (uint32_t)idx * 2u, src = (uint32_t)(idx + removed) * 2u;
    for (; n > 0; n--, dst += 2u, src += 2u) {
        uint32_t d = GUEST_U32(self + 8u);
        *GUEST(uint16_t, dst + d) = *GUEST(uint16_t, src + d);
    }
    GUEST_U32(self) = GUEST_U32(self) - (uint32_t)removed;
    return GUEST_U32(self);
}

void leaves_glue_u16_array_erase(void)
{
    g_eax = u16_array_erase(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int leaves_writes_u16_array_erase(GuestRange *out, int max)
{
    uint32_t self = g_ecx, data = GUEST_U32(self + 8u), first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(self) * 2u - last + data) >> 1;
    int32_t idx = (int32_t)(first - data) >> 1;
    int k = leaves_add_range(out, max, 0, self, 4);
    if (n > 0) {
        if (n > 6 * 256)
            return -1;
        k = leaves_add_range(out, max, k, data + (uint32_t)idx * 2u, (uint32_t)n * 2u);
    }
    return k;
}

/* 0x00021490: set bit 0 of +0x4C when the dword the argument points to is
 * 0. eax = argument 0. ret 8. */
void leaves_glue_flag_4c_if_zero(void)
{
    uint32_t p = guest_arg(0);
    if (GUEST_U32(p) == 0)
        GUEST_U32(g_ecx + 0x4Cu) |= 1u;
    g_eax = p;
    guest_return(8);
}

int leaves_writes_ecx_4c_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x4Cu, 4); }

/* 0x00113FA0: classify an id (argument 0): 0xE39A0696 -> 0;
 * 0x069F112B, 0xFCDBD17E -> 2; 0x777CAF31 -> 3; anything else -> 1.
 * ret 8. */
void leaves_glue_classify_id(void)
{
    uint32_t id = guest_arg(0);
    g_eax = id == 0xE39A0696u ? 0u
          : (id == 0x069F112Bu || id == 0xFCDBD17Eu) ? 2u
          : id == 0x777CAF31u ? 3u : 1u;
    guest_return(8);
}

/* 0x00171F20: clear the byte +0x44 of every 0x50-byte record (array +0x1B0,
 * count +0x1B4) and the dword +0x10 of every 0x20-byte record (array
 * +0x2100, count +0x2104); counts reloaded every step. eax = the second
 * count reached (0 when empty). */
void leaves_glue_reset_record_flags(void)
{
    uint32_t self = g_ecx, i;
    for (i = 0; (int32_t)i < (int32_t)GUEST_U32(self + 0x1B4u); i++)
        *GUEST(uint8_t, GUEST_U32(self + 0x1B0u) + i * 0x50u + 0x44u) = 0;
    for (i = 0; (int32_t)i < (int32_t)GUEST_U32(self + 0x2104u); i++)
        GUEST_U32(GUEST_U32(self + 0x2100u) + i * 0x20u + 0x10u) = 0;
    g_eax = i;
    guest_return(0);
}

int leaves_writes_reset_record_flags(GuestRange *out, int max)
{
    int32_t a = (int32_t)GUEST_U32(g_ecx + 0x1B4u), b = (int32_t)GUEST_U32(g_ecx + 0x2104u);
    int n = 0;
    if (a > 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x1B0u) + 0x44u, (uint32_t)(a - 1) * 0x50u + 1u);
    if (b > 0 && n >= 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x2100u) + 0x10u, (uint32_t)(b - 1) * 0x20u + 4u);
    return n;
}

/* 0x000F2630: copy constructor: the base vtable (0x0023407C) is stored,
 * then the class's own (0x00234E24); then the id at +0x04, the byte +0x3C,
 * +0x20..+0x2F and +0x08..+0x13 are copied from the source (argument).
 * eax = this. ret 4. */
void leaves_glue_copy_construct_234e24(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    GUEST_U32(d) = 0x0023407Cu;
    GUEST_U32(d + 4u) = GUEST_U32(s + 4u);
    GUEST_U32(d) = 0x00234E24u;
    *GUEST(uint8_t, d + 0x3Cu) = *GUEST(uint8_t, s + 0x3Cu);
    copy_dwords(d + 0x20u, s + 0x20u, 4);
    copy_dwords(d + 0x08u, s + 0x08u, 3);
    g_eax = d;
    g_ecx = GUEST_U32(s + 0x10u);
    guest_return(4);
}

int leaves_writes_ecx_3d(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3D); }

/* 0x000E2470: construct from a descriptor (argument): vtable 0x00234308,
 * +0x3C := -1, +0x04..+0x14 zeroed, word +0xD4 := 0xFFFF; then +0x04 :=
 * desc +0x04, +0x2C := desc +0x34 | 2, +0x30 := desc +0x30, +0x20..+0x28 :=
 * desc +0x14..+0x1C, +0x40..+0x4C := desc +0x20..+0x2C; +0xDC/+0xE0 := 0.
 * eax = this. ret 4. */
void leaves_glue_construct_234308(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    GUEST_U32(d) = 0x00234308u;
    GUEST_U32(d + 0x3Cu) = 0xFFFFFFFFu;
    for (uint32_t off = 4; off <= 0x14u; off += 4u)
        GUEST_U32(d + off) = 0;
    *GUEST(uint16_t, d + 0xD4u) = 0xFFFFu;
    GUEST_U32(d + 4u) = GUEST_U32(s + 4u);
    GUEST_U32(d + 0x2Cu) = GUEST_U32(s + 0x34u) | 2u;
    GUEST_U32(d + 0x30u) = GUEST_U32(s + 0x30u);
    copy_dwords(d + 0x20u, s + 0x14u, 3);
    copy_dwords(d + 0x40u, s + 0x20u, 4);
    GUEST_U32(d + 0xDCu) = 0;
    GUEST_U32(d + 0xE0u) = 0;
    g_eax = d;
    g_edx = 0;
    g_ecx = GUEST_U32(s + 0x2Cu);
    guest_return(4);
}

int leaves_writes_ecx_e4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0xE4); }

/* 0x000F25F0: default constructor of the 0x00234E24 class: id 0, +0x08..
 * +0x10 = 0.0, +0x20..+0x2C = 1.0 (the constant at 0x00225C28), byte +0x3C
 * = 0. eax = this. */
void leaves_glue_construct_234e24(void)
{
    uint32_t d = g_ecx, one = GUEST_U32(CONST_ONE_VA);
    GUEST_U32(d) = 0x00234E24u;
    GUEST_U32(d + 4u) = 0;
    for (uint32_t off = 8; off <= 0x10u; off += 4u)
        GUEST_U32(d + off) = 0;
    for (uint32_t off = 0x20; off <= 0x2Cu; off += 4u)
        GUEST_U32(d + off) = one;
    *GUEST(uint8_t, d + 0x3Cu) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

/* 0x000C3A10: +0x14 += the argument. eax = the argument. ret 4. */
void leaves_glue_add_14(void)
{
    g_eax = guest_arg(0);
    g_edx = GUEST_U32(g_ecx + 0x14u) + g_eax;
    GUEST_U32(g_ecx + 0x14u) = g_edx;
    guest_return(4);
}

int leaves_writes_ecx_14_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x14u, 4); }

/* 0x000FBFF0: move an item (argument) to the tail of the intrusive list at
 * +0x44 {next, prev, -, link offset +0x0C, count +0x10}; the item's link
 * {next, prev, item} sits at item + offset. If the link's item field is 0
 * the original unlinks the list head itself instead (no check; kept).
 * Unlink, zero the link, count - 1; relink at the tail -- the link's fields
 * are skipped when its address is 0 -- count + 1. eax = the list. ret 4. */
void leaves_glue_list_move_to_tail(void)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, next, prev, tail;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(e) = 0;
    GUEST_U32(e + 4u) = 0;
    GUEST_U32(e + 8u) = 0;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) - 1u;
    e = GUEST_U32(list + 0x0Cu) + item;
    tail = GUEST_U32(list + 4u);
    if (e) {
        GUEST_U32(e) = list;
        GUEST_U32(e + 4u) = tail;
        GUEST_U32(e + 8u) = item;
    }
    GUEST_U32(list + 4u) = e;
    GUEST_U32(tail) = e;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) + 1u;
    g_ecx = GUEST_U32(list + 0x10u);
    g_edx = tail;
    g_eax = list;
    guest_return(4);
}

int leaves_writes_list_move_to_tail(GuestRange *out, int max)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, e2 = e, next, prev, tail;
    int n;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    tail = next == list ? prev : GUEST_U32(list + 4u);
    n = leaves_add_range(out, max, 0, e, 12);
    n = leaves_add_range(out, max, n, prev, 4);
    n = leaves_add_range(out, max, n, next + 4u, 4);
    n = leaves_add_range(out, max, n, list, 0x14);
    n = leaves_add_range(out, max, n, e2, 12);
    return leaves_add_range(out, max, n, tail, 4);
}

/* ------------------------------------------------------------ batch 16 */

/* 0x000F8160: read n bytes (argument 1) of 8 bits each from the bit stream
 * (see bitstream_read, 0x000F8110) into dst (argument 0). The count is kept
 * in its own argument slot and counted down to 0 there (kept). eax = the
 * count as left (0), or n when n <= 0. ret 8. */
void leaves_glue_bitstream_read_bytes(void)
{
    uint32_t s = g_ecx, dst = guest_arg(0);
    int32_t n = (int32_t)guest_arg(1);
    if (n > 0) {
        for (; n > 0; n--) {
            *GUEST(uint8_t, dst++) = (uint8_t)bitstream_read(s, 8);
            GUEST_U32(g_esp + 8u) = (uint32_t)(n - 1);
        }
        g_eax = 0;
    } else {
        g_eax = (uint32_t)n;
    }
    guest_return(8);
}

int leaves_writes_bitstream_read_bytes(GuestRange *out, int max)
{
    int32_t n = (int32_t)guest_arg(1);
    int k = leaves_add_range(out, max, 0, g_ecx, 5);
    if (n > 0) {
        if (n > 6 * 512)
            return -1;
        k = leaves_add_range(out, max, k, guest_arg(0), (uint32_t)n);
    }
    return k;
}

/* 0x0006B7E0 */
void leaves_glue_is_e60ee861_or_4bc2f208(void)
{
    static const uint32_t ids[] = { 0xE60EE861u, 0x4BC2F208u };
    glue_id_in_set(ids, 2);
}

/* 0x001131D0: in the list at +0x18 (circular, sentinel; payload at node
 * +0x08) find the payload whose +0x10 object has the key (argument) at its
 * +0x04. Returns the payload or 0. ret 4. */
void leaves_glue_list_18_find(void)
{
    uint32_t head = g_ecx + 0x18u, key = guest_arg(0), r = 0;
    for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n)) {
        uint32_t e = GUEST_U32(n + 8u);
        if (GUEST_U32(GUEST_U32(e + 0x10u) + 4u) == key) {
            r = e;
            break;
        }
    }
    g_edx = head;
    g_eax = r;
    guest_return(4);
}

/* 0x000417A0: 1 when the flags (+0x00) share a bit with the mask
 * (argument), else 0. ret 4. */
void leaves_glue_flags_any(void)
{
    g_eax = (GUEST_U32(g_ecx) & guest_arg(0)) != 0;
    guest_return(4);
}

/* 0x00105C20: 1 when the byte +0xC6 is set and the +0x1C object's byte
 * +0x189 is set, else 0. */
void leaves_glue_flag_c6_and_189(void)
{
    g_eax = (*GUEST(uint8_t, g_ecx + 0xC6u) &&
             *GUEST(uint8_t, GUEST_U32(g_ecx + 0x1Cu) + 0x189u)) ? 1u : 0u;
    guest_return(0);
}

/* 0x0001E280: copy a tagged 16-byte value (argument): the tag first, then
 * -- after re-reading the tag, which only chooses between two code paths
 * that copy the same three dwords -- the rest. eax = the last dword. ret 4. */
void leaves_glue_copy_tagged16(void)
{
    uint32_t d = g_ecx, s = guest_arg(0), tag;
    GUEST_U32(d) = GUEST_U32(s);
    tag = GUEST_U32(s);
    copy_dwords(d + 4u, s + 4u, 3);
    g_edx = GUEST_U32(s + 8u);
    g_eax = GUEST_U32(s + 12u);
    if (tag != 2u)
        g_ecx = d + 4u;
    guest_return(4);
}

int leaves_writes_ecx_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 16); }

/* 0x00066840: the +0x24 of the object at +0x40 when there is one, else
 * +0x04. */
void leaves_glue_field_40_24_or_4(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x40u);
    g_eax = p ? GUEST_U32(p + 0x24u) : GUEST_U32(g_ecx + 4u);
    guest_return(0);
}

/* 0x00108000: set or clear bit 7 of the owner's (+0x00) +0x2C by the byte
 * argument. Setting is skipped when the owner's +0x18 object (or, for one
 * of type 7 at its +0x10, the object at its +0x20) has bit 4 of its +0x18.
 * eax: al = the flag over the caller's bytes when clearing; else the last
 * object pointer loaded. ret 4. */
void leaves_glue_set_flag_80(void)
{
    uint8_t on = *GUEST(uint8_t, g_esp + 4u);
    uint32_t obj = GUEST_U32(g_ecx);
    g_ecx = obj;
    g_eax = (g_eax & ~0xFFu) | on;
    if (!on) {
        GUEST_U32(obj + 0x2Cu) &= ~0x80u;
    } else {
        uint32_t p = GUEST_U32(obj + 0x18u);
        g_eax = p;
        if (p) {
            if (GUEST_U32(p + 0x10u) == 7u)
                g_eax = p = GUEST_U32(p + 0x20u);
            if (p && (*GUEST(uint8_t, p + 0x18u) & 0x10u)) {
                guest_return(4);
                return;
            }
        }
        GUEST_U32(obj + 0x2Cu) |= 0x80u;
    }
    guest_return(4);
}

int leaves_writes_owner_2c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4); }

/* 0x000F3360: the distance covered by detail level n (argument) of the
 * lod_index scheme (0x000F34D0): s * 2^n, s = min(scale * size + bias, cap)
 * as there (SSE single; a NaN s is kept), 2^n stored over the argument
 * slot as an integer first (1 << (n & 31); kept), then multiplied on the x87
 * and rounded. ST0; eax = 2^n. Not biased by DAH_LOD_BIAS. ret 4. */
void leaves_glue_lod_level_distance(void)
{
    uint32_t self = g_ecx, g = GUEST_U32(LOD_GLOBALS_VA);
    float cap = *GUEST(float, self + 0x48u);
    float s = *GUEST(float, g + 0x280u) * *GUEST(float, self + 0x3Cu) + *GUEST(float, g + 0x284u);
    float local = (s > cap) ? cap : s;
    uint32_t n = guest_arg(0), p = 1u << (n & 31u);
    GUEST_U32(g_esp + 4u) = p;
    g_eax = p;
    g_ecx = n;
    guest_return(4);
    guest_return_st0(x87_round((double)(int32_t)p * local));
}

/* ------------------------------------------------------------ batch 17 */

/* 0x000507B0: thread a pool's free list: free head (+0x14) := base (+0x0C),
 * and each of the first count - 1 elements (count +0x04, element size +0x08)
 * points at the next. Fields reloaded every step. eax = count - 1. */
void leaves_glue_pool_thread_free_list(void)
{
    uint32_t self = g_ecx, i = 0;
    GUEST_U32(self + 0x14u) = GUEST_U32(self + 0x0Cu);
    g_eax = GUEST_U32(self + 4u) - 1u;
    if ((int32_t)g_eax > 0) {
        do {
            uint32_t size = GUEST_U32(self + 8u), base = GUEST_U32(self + 0x0Cu);
            GUEST_U32(size * i + base) = size * (i + 1u) + base;
            i++;
            g_eax = GUEST_U32(self + 4u) - 1u;
        } while ((int32_t)i < (int32_t)g_eax);
    }
    g_edx = i;
    guest_return(0);
}

int leaves_writes_pool_thread_free_list(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(g_ecx + 4u) - 1;
    uint32_t size = GUEST_U32(g_ecx + 8u), span;
    int k = leaves_add_range(out, max, 0, g_ecx + 0x14u, 4);
    if (n <= 0)
        return k;
    span = (uint32_t)(n - 1) * size + 4u;
    if (span > 6u * 512u || size < 4u)
        return -1;
    return leaves_add_range(out, max, k, GUEST_U32(g_ecx + 0x0Cu), span);
}

/* 0x0008C370 */
void leaves_glue_is_one_of_four_ids_b(void)
{
    static const uint32_t ids[] = { 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 4);
}

/* 0x001161B0: reset: bytes +0x12D, +0x12C and dwords +0x114, +0x118, +0x130
 * := 0. eax = 0. */
void leaves_glue_reset_114(void)
{
    uint32_t s = g_ecx;
    *GUEST(uint8_t, s + 0x12Du) = 0;
    *GUEST(uint8_t, s + 0x12Cu) = 0;
    GUEST_U32(s + 0x114u) = 0;
    GUEST_U32(s + 0x118u) = 0;
    GUEST_U32(s + 0x130u) = 0;
    g_eax = 0;
    guest_return(0);
}

int leaves_writes_ecx_114_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x114u, 0x20); }

/* 0x000FBC60: set the byte flag +0x04 (argument); turning it off clears
 * +0x58. al = the new flag. ret 4. */
void leaves_glue_set_flag_4(void)
{
    uint8_t was = *GUEST(uint8_t, g_ecx + 4u), on = *GUEST(uint8_t, g_esp + 4u);
    *GUEST(uint8_t, g_ecx + 4u) = on;
    if (was && !on)
        GUEST_U32(g_ecx + 0x58u) = 0;
    g_eax = (g_eax & ~0xFFu) | on;
    guest_return(4);
}

int leaves_writes_set_flag_4(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 4u, 1);
    return leaves_add_range(out, max, n, g_ecx + 0x58u, 4);
}

/* 0x000C0A40: +0x40 := the 16 bytes at the argument. eax = it. ret 4. */
void leaves_glue_set_vec4_40(void)
{
    uint32_t src = guest_arg(0);
    copy_dwords(g_ecx + 0x40u, src, 4);
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_40_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x40u, 16); }

/* 0x00089870: entry ecx of the 16-byte table *0x00249AE0. */
void leaves_glue_table_249ae0_at(void)
{
    uint32_t t = GUEST_U32(0x00249AE0u);
    g_eax = (g_ecx << 4) + t;
    g_ecx = t;
    guest_return(0);
}

/* 0x00089850: is ecx in [0, 3)? */
void leaves_glue_index_below_3(void)
{
    g_eax = (int32_t)g_ecx >= 0 && (int32_t)g_ecx < 3;
    guest_return(0);
}

/* 0x0010C4D0: constructor: +0x00 := the argument; two empty intrusive lists
 * at +0x04 and +0x18 ({next = prev = self, 0, link offset 0x6C, 0}); +0x2C
 * := 10. eax = this. ret 4. */
static void list_init_6c(uint32_t l)
{
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    GUEST_U32(l + 0x0Cu) = 0x6Cu;
    GUEST_U32(l + 0x10u) = 0;
}

void leaves_glue_construct_two_lists(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = guest_arg(0);
    list_init_6c(d + 4u);
    list_init_6c(d + 0x18u);
    GUEST_U32(d + 0x2Cu) = 10u;
    g_eax = d;
    g_ecx = 0;
    g_edx = d + 0x18u;
    guest_return(4);
}

int leaves_writes_ecx_30b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x30); }

/* 0x0010E150: constructor: vtable 0x00235DC8, +0x04 := 0, an empty list at
 * +0x08 {self, self, 0}, +0x14 := the argument, bytes +0x18 := 1 and +0x19
 * := 0. eax = this. ret 4. */
void leaves_glue_construct_235dc8(void)
{
    uint32_t d = g_ecx, l = d + 8u;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d) = 0x00235DC8u;
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    g_ecx = guest_arg(0);
    GUEST_U32(d + 0x14u) = g_ecx;
    *GUEST(uint8_t, d + 0x18u) = 1;
    *GUEST(uint8_t, d + 0x19u) = 0;
    g_eax = d;
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_1a(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1A); }

/* ------------------------------------------------------------ batch 18 */

/* 0x000C36D0: initialise: +0x00, +0x04, +0x0C, +0x10 := 0, +0x14 :=
 * 0x80000000, byte +0x08 := 1. eax = this. */
void leaves_glue_init_c36d0(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 0;
    GUEST_U32(d + 0x14u) = 0x80000000u;
    GUEST_U32(d) = 0;
    GUEST_U32(d + 4u) = 0;
    *GUEST(uint8_t, d + 8u) = 1;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_ecx_18(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x18); }

/* 0x00165160: constructor of a transform node with a parent (argument):
 * +0x0C := parent, word +0x06 := 1 (its own reference count), +0x08 := 0,
 * vtable 0x0023A35C, an identity 3x3 at +0x10 (rows 16 bytes apart; 1.0 at
 * +0x10, +0x24, +0x38), +0x40..+0x4F zero; then the parent's reference
 * count (word +0x06) goes up. eax = this. ret 4. */
void leaves_glue_construct_23a35c(void)
{
    uint32_t d = g_ecx, parent = guest_arg(0);
    GUEST_U32(d + 0x0Cu) = parent;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d) = 0x0023A35Cu;
    for (uint32_t off = 0x10; off < 0x40u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x10u) = 0x3F800000u;
    GUEST_U32(d + 0x24u) = 0x3F800000u;
    GUEST_U32(d + 0x38u) = 0x3F800000u;
    for (uint32_t off = 0x40; off < 0x50u; off += 4u)
        GUEST_U32(d + off) = 0;
    g_ecx = GUEST_U32(d + 0x0Cu);
    *GUEST(uint16_t, g_ecx + 6u) = (uint16_t)(*GUEST(uint16_t, g_ecx + 6u) + 1u);
    g_eax = d;
    guest_return(4);
}

int leaves_writes_construct_23a35c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x50);
    return leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* 0x00101300: widen a string: copy chars (ecx) into 16-bit chars (edx),
 * sign-extended, at most max (argument) of them, then a 0 terminator. When
 * the copy reaches max the terminator overwrites the last char -- and with
 * max <= 0 and a non-empty string it lands one slot before the buffer
 * (kept). eax = the terminator's index. ret 4. */
static int32_t widen_count(uint32_t src, int32_t max)
{
    int32_t i = 0;
    if (*GUEST(uint8_t, src)) {
        while (i < max) {
            uint8_t next = *GUEST(uint8_t, src + (uint32_t)i + 1u);
            i++;
            if (!next)
                break;
        }
    }
    return i == max ? i - 1 : i;
}

void leaves_glue_widen_string(void)
{
    uint32_t src = g_ecx, dst = g_edx;
    int32_t max = (int32_t)guest_arg(0), i = 0;
    if (*GUEST(uint8_t, src)) {
        while (i < max) {
            uint8_t next;
            *GUEST(int16_t, dst + 2u * (uint32_t)i) = (int16_t)*GUEST(int8_t, src + (uint32_t)i);
            next = *GUEST(uint8_t, src + (uint32_t)i + 1u);
            i++;
            if (!next)
                break;
        }
    }
    if (i == max)
        i--;
    *GUEST(uint16_t, dst + 2u * (uint32_t)i) = 0;
    g_eax = (uint32_t)i;
    guest_return(4);
}

int leaves_writes_widen_string(GuestRange *out, int max_r)
{
    int32_t end = widen_count(g_ecx, (int32_t)guest_arg(0));
    if (end < 0)
        return leaves_add_range(out, max_r, 0, g_edx + 2u * (uint32_t)end, 2);
    if (end > 6 * 256)
        return -1;
    return leaves_add_range(out, max_r, 0, g_edx, ((uint32_t)end + 1u) * 2u);
}

/* 0x000D5480: ASCII lowercase of the char in cl (sign-extended result). */
void leaves_glue_ascii_lower(void)
{
    int8_t c = (int8_t)(g_ecx & 0xFFu);
    g_eax = (uint32_t)(int32_t)(c >= 'A' && c <= 'Z' ? c + 0x20 : c);
    guest_return(0);
}

/* 0x000C8260: out (ecx) := three vectors (argument 1) each transformed by
 * m (argument 0) as a combination of its rows (see 0x000B8C70): all four
 * lanes, SSE single, one vector at a time. eax = past the source. ret 8. */
void leaves_glue_mat3_transform3(void)
{
    uint32_t out = g_ecx, src = guest_arg(1), m = guest_arg(0);
    const float *mf = GUEST(const float, m);
    for (uint32_t k = 0; k < 3; k++) {
        const float *v = GUEST(const float, src + 16u * k);
        float r[4];
        for (int i = 0; i < 4; i++)
            r[i] = (mf[i] * v[0] + mf[4 + i] * v[1]) + mf[8 + i] * v[2];
        memcpy(GUEST(float, out + 16u * k), r, sizeof r);
    }
    g_ecx = out - src;
    g_edx = m;
    g_eax = src + 48u;
    guest_return(8);
}

int leaves_writes_ecx_48(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 48); }

/* 0x000E6380: out (edx) := the position of the handle's (cx) object: its
 * +0x08, +0x0C and +0x1C (the entry re-read each time); zeros for a
 * negative handle (eax = 0 then). eax = the object otherwise. */
void leaves_glue_handle_position(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    uint32_t out = g_edx;
    if (h < 0) {
        GUEST_U32(out) = 0;
        GUEST_U32(out + 4u) = 0;
        GUEST_U32(out + 8u) = 0;
        g_eax = 0;
    } else {
        uint32_t slot = HANDLE_TABLE_VA + 20u * (uint32_t)(int32_t)h;
        GUEST_U32(out) = GUEST_U32(GUEST_U32(slot) + 8u);
        GUEST_U32(out + 4u) = GUEST_U32(GUEST_U32(slot) + 0x0Cu);
        g_eax = GUEST_U32(slot);
        g_ecx = GUEST_U32(g_eax + 0x1Cu);
        GUEST_U32(out + 8u) = g_ecx;
    }
    guest_return(0);
}

int leaves_writes_edx_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_edx, 12); }

/* 0x000F35B0: append an item (argument) to the intrusive list this is
 * (see 0x000FBFF0): link at item + offset (+0x0C), its fields skipped when
 * that address is 0; count (+0x10) + 1. eax = the link. ret 4. */
void leaves_glue_list_append(void)
{
    uint32_t list = g_ecx, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, tail = GUEST_U32(list + 4u);
    if (e) {
        GUEST_U32(e) = list;
        GUEST_U32(e + 4u) = tail;
        GUEST_U32(e + 8u) = item;
    }
    GUEST_U32(list + 4u) = e;
    GUEST_U32(tail) = e;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) + 1u;
    g_edx = tail;
    g_eax = e;
    guest_return(4);
}

int leaves_writes_list_append(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(0);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = leaves_add_range(out, max, n, e, 12);
    return leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
}

/* 0x000E8600: constructor: +0x04..+0x0C := 0, +0x10 := 13, word +0x18 := 0,
 * an empty list at +0x20 {self, self, 0}; vtables 0x00234ABC at +0x00 and
 * 0x00234AB4 at +0x1C (0x00234938 is stored there first). eax = this. */
void leaves_glue_construct_234abc(void)
{
    uint32_t d = g_ecx, l = d + 0x20u;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 13u;
    *GUEST(uint16_t, d + 0x18u) = 0;
    GUEST_U32(d + 0x1Cu) = 0x00234938u;
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    GUEST_U32(d) = 0x00234ABCu;
    GUEST_U32(d + 0x1Cu) = 0x00234AB4u;
    g_eax = d;
    g_edx = 0;
    g_ecx = l;
    guest_return(0);
}

int leaves_writes_ecx_2c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x2C); }

/* ------------------------------------------------------------ batch 19 */

/* 0x00031BF0: constructor: +0x00 := the argument, +0x04 := 0, an empty
 * list at +0x08 {self, self, 0, 0}. eax = this. ret 4. */
void leaves_glue_construct_owner_list8(void)
{
    uint32_t d = g_ecx, l = d + 8u;
    GUEST_U32(d) = guest_arg(0);
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    GUEST_U32(l + 12u) = 0;
    g_eax = d;
    g_ecx = 0;
    g_edx = l;
    guest_return(4);
}

/* 0x00035760: constructor: +0x00 := the argument, +0x04..+0x0C := 0, bytes
 * +0x10, +0x11 := 0. eax = this. ret 4. */
void leaves_glue_construct_owner_12(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = guest_arg(0);
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 12u) = 0;
    *GUEST(uint8_t, d + 0x10u) = 0;
    *GUEST(uint8_t, d + 0x11u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(4);
}

int leaves_writes_ecx_12x(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x12); }

/* 0x0004F6B0: select the 16-byte entry keyed by the argument in the array
 * {data +0x00, count +0x04} (key in its first dword): +0x10 := the entry,
 * al = 1. Not found: al = 0 over the index reached. ret 4. */
void leaves_glue_select_keyed16(void)
{
    uint32_t self = g_ecx, key = guest_arg(0), i = 0;
    uint32_t data = GUEST_U32(self);
    g_edx = GUEST_U32(self + 4u);
    if (g_edx) {
        for (g_edx = data; ; ) {
            if (GUEST_U32(g_edx) == key) {
                uint32_t e = (i << 4) + data;
                GUEST_U32(self + 0x10u) = e;
                g_eax = (e & ~0xFFu) | 1u;
                guest_return(4);
                return;
            }
            i++;
            g_edx += 16u;
            if (i >= GUEST_U32(self + 4u))
                break;
        }
    }
    g_eax = i & ~0xFFu;
    guest_return(4);
}

int leaves_writes_ecx_10_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 4); }

/* 0x000D09B0: the 20-byte slot (table 0x002789B0, index = the low three
 * bits) a handle in ecx names: valid when bit 19 is set, the slot's +0x04 is
 * non-zero and its +0x08 equals the handle. Returns the slot or 0. */
void leaves_glue_slot_2789b0_from_handle(void)
{
    uint32_t h = g_ecx, r = 0;
    if (h & 0x80000u) {
        uint32_t slot = 0x002789B0u + (h & 7u) * 20u;
        g_edx = GUEST_U32(slot + 4u);
        if (g_edx && GUEST_U32(slot + 8u) == h)
            r = slot;
    }
    g_eax = r;
    guest_return(0);
}

/* 0x00107960: the address of a material/colour block for this item. The
 * owner (+0x00) gives a source object (+0x18) and a fallback (+0x1C). A
 * type-7 source is replaced by the one at its +0x20; then a type-0 source
 * means "the fallback's" (+0x40 of it, or for a type-7 source, the block
 * its +0x40 points at, + 0x40), type 12 means the source's own +0x24, and
 * anything else -- or no source -- means +0x84 of the +0x28 object. */
void leaves_glue_material_block(void)
{
    uint32_t self = g_ecx, owner = GUEST_U32(self);
    uint32_t src = GUEST_U32(owner + 0x18u), fb = GUEST_U32(owner + 0x1Cu), r;
    g_edx = fb;
    if (!src)
        r = GUEST_U32(self + 0x28u) + 0x84u;
    else {
        uint32_t t = GUEST_U32(src + 0x10u);
        if (t == 7u) {
            src = GUEST_U32(src + 0x20u);
            t = GUEST_U32(src + 0x10u);
            if (t == 0) {
                g_eax = GUEST_U32(fb + 0x40u) + 0x40u;
                guest_return(0);
                return;
            }
        } else if (t == 0) {
            g_eax = fb + 0x40u;
            guest_return(0);
            return;
        }
        r = t == 12u ? src + 0x24u : GUEST_U32(self + 0x28u) + 0x84u;
    }
    g_eax = r;
    guest_return(0);
}

/* 0x00164B50: constructor (vtable 0x0023A2D8) with an argument stored at
 * +0x24: word +0x06 := 1, +0x08 := 0, +0x10..+0x1C := 1.0, +0x20 := 0.05,
 * +0x28 := this + 0x34, +0x2C := 0, +0x30 := 0x80000001, +0x50/+0x54/+0x58/
 * +0x5C := 0, +0x60 := 1. eax = this. ret 4. */
void leaves_glue_construct_23a2d8(void)
{
    uint32_t d = g_ecx, a = guest_arg(0), c = d + 0x34u;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d) = 0x0023A2D8u;
    GUEST_U32(d + 0x28u) = c;
    GUEST_U32(d + 0x2Cu) = 0;
    GUEST_U32(d + 0x30u) = 0x80000001u;
    GUEST_U32(c + 0x20u) = 0;
    GUEST_U32(c + 0x28u) = 0;
    GUEST_U32(c + 0x2Cu) = 1;
    GUEST_U32(c + 0x24u) = 0;
    GUEST_U32(c + 0x1Cu) = 0;
    for (uint32_t off = 0x10; off < 0x20u; off += 4u)
        GUEST_U32(d + off) = 0x3F800000u;
    GUEST_U32(d + 0x20u) = 0x3D4CCCCDu;
    GUEST_U32(d + 0x24u) = a;
    g_eax = d;
    g_edx = 0;
    g_ecx = a;
    guest_return(4);
}

int leaves_writes_ecx_64(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x64); }

/* 0x000CE5C0: store the argument in the first free (-1) of the 256 slots
 * at +0x2C04 -- or, when none is free, in the dword just past them (kept).
 * eax = the slot index. ret 4. */
static uint32_t free_slot_2c04(uint32_t self)
{
    uint32_t i = 0;
    while (i < 256u && GUEST_U32(self + 0x2C04u + 4u * i) != 0xFFFFFFFFu)
        i++;
    return i;
}

void leaves_glue_store_in_free_slot(void)
{
    uint32_t i = free_slot_2c04(g_ecx);
    g_edx = guest_arg(0);
    GUEST_U32(g_ecx + 0x2C04u + 4u * i) = g_edx;
    g_eax = i;
    guest_return(4);
}

int leaves_writes_store_in_free_slot(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, g_ecx + 0x2C04u + 4u * free_slot_2c04(g_ecx), 4);
}

/* 0x000B9AA0: strcmp (cdecl): 0, or -1 / 1 by the first differing byte
 * compared unsigned. */
void leaves_glue_strcmp_b9aa0(void)
{
    uint32_t a = guest_arg(0), b = guest_arg(1);
    uint8_t x, y;
    for (;; a++, b++) {
        x = *GUEST(uint8_t, a);
        y = *GUEST(uint8_t, b);
        if (x != y || !x)
            break;
    }
    g_eax = x == y ? 0u : x < y ? 0xFFFFFFFFu : 1u;
    guest_return(0);
}

/* 0x000F8CF0: erase the nodes [first, last) (arguments 1, 2) from a list
 * (count +0x08), each unlinked, zeroed, pushed on the free list (+0x1C) and
 * counted down in +0x20. *out (argument 0) := last; eax = out. ret 12. */
void leaves_glue_list_erase_range(void)
{
    uint32_t self = g_ecx, out = guest_arg(0), n = guest_arg(1), last = guest_arg(2);
    while (n != last) {
        uint32_t next = GUEST_U32(n), prev = GUEST_U32(n + 4u);
        GUEST_U32(prev) = next;
        GUEST_U32(next + 4u) = prev;
        GUEST_U32(n) = 0;
        GUEST_U32(n + 4u) = 0;
        GUEST_U32(self + 8u) = GUEST_U32(self + 8u) - 1u;
        GUEST_U32(n) = GUEST_U32(self + 0x1Cu);
        GUEST_U32(self + 0x1Cu) = n;
        GUEST_U32(self + 0x20u) = GUEST_U32(self + 0x20u) - 1u;
        n = next;
    }
    GUEST_U32(out) = n;
    g_edx = n;
    g_eax = out;
    guest_return(12);
}

int leaves_writes_list_erase_range(GuestRange *out, int max)
{
    uint32_t n = guest_arg(1), last = guest_arg(2);
    int k = leaves_add_range(out, max, 0, guest_arg(0), 4);
    if (n == last)
        return k;
    k = leaves_add_range(out, max, k, g_ecx + 8u, 0x1C);
    k = leaves_add_range(out, max, k, GUEST_U32(n + 4u), 4);
    k = leaves_add_range(out, max, k, last + 4u, 4);
    for (int i = 0; n != last; n = GUEST_U32(n), i++) {
        if (i >= 3)
            return -1;
        k = leaves_add_range(out, max, k, n, 8);
    }
    return k;
}

/* ------------------------------------------------------------ batch 20 */

/* 0x000B9690: element (+0x08 + i) of the dword array at (+0x00)+4, i = the
 * argument. ret 4. */
void leaves_glue_array_at_offset(void)
{
    uint32_t base = GUEST_U32(g_ecx);
    g_edx = guest_arg(0);
    g_eax = GUEST_U32(base + (GUEST_U32(g_ecx + 8u) + g_edx) * 4u + 4u);
    g_ecx = base;
    guest_return(4);
}

/* 0x000C0330: *out (argument) := the 32 bytes at +0x60. eax = out. ret 4. */
void leaves_glue_get_pair_60(void)
{
    uint32_t out = guest_arg(0);
    copy_dwords(out, g_ecx + 0x60u, 8);
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_32(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 32); }

/* 0x00093C90: constructor: +0x00 := argument 0, +0x04 := 0, +0x08 := 1.0,
 * +0x0C := 0, byte +0x10 := argument 1. eax = this. ret 8. */
void leaves_glue_construct_owner_scale(void)
{
    uint32_t d = g_ecx;
    uint8_t b = *GUEST(uint8_t, g_esp + 8u);
    GUEST_U32(d) = guest_arg(0);
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0x3F800000u;
    GUEST_U32(d + 12u) = 0;
    *GUEST(uint8_t, d + 0x10u) = b;
    g_edx = (g_edx & ~0xFFu) | b;
    g_eax = d;
    g_ecx = 0;
    guest_return(8);
}

int leaves_writes_ecx_11(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x11); }

/* 0x000CFE90: retarget a value (x, over time t, flag; arguments). When t
 * exceeds the epsilon at 0x00232A1C: rate +0x28 := (x - start +0x20) / t,
 * and bit 5 of the byte +0x46 := flag && x < epsilon (al = flag). Otherwise
 * (a NaN t included) the value jumps: start := x, rate := 0. Either way the
 * target +0x24 := x. SSE single. ret 12. */
void leaves_glue_retarget(void)
{
    uint32_t s = g_ecx;
    float x = *GUEST(float, g_esp + 4u), t = *GUEST(float, g_esp + 8u);
    float eps = *GUEST(float, 0x00232A1Cu);
    if (t > eps) {
        uint8_t flag = *GUEST(uint8_t, g_esp + 12u);
        *GUEST(float, s + 0x28u) = (x - *GUEST(float, s + 0x20u)) / t;
        g_eax = (g_eax & ~0xFFu) | flag;
        if (flag && eps > x)
            *GUEST(uint8_t, s + 0x46u) |= 0x20u;
        else
            *GUEST(uint8_t, s + 0x46u) &= (uint8_t)~0x20u;
    } else {
        *GUEST(float, s + 0x20u) = x;
        GUEST_U32(s + 0x28u) = 0;
    }
    *GUEST(float, s + 0x24u) = x;
    guest_return(12);
}

int leaves_writes_retarget(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x20u, 12);
    return leaves_add_range(out, max, n, g_ecx + 0x46u, 1);
}

/* 0x000C39E0: subtract a delta (argument 1; argument 0 unused): +0x0C -=
 * d+4, +0x10 -= d+8, +0x18 -= d+0x0C. eax = d+0x0C. ret 8. */
void leaves_glue_sub_delta(void)
{
    uint32_t s = g_ecx, d = guest_arg(1);
    GUEST_U32(s + 0x0Cu) -= GUEST_U32(d + 4u);
    GUEST_U32(s + 0x10u) -= GUEST_U32(d + 8u);
    g_eax = GUEST_U32(d + 0x0Cu);
    g_edx = GUEST_U32(s + 0x18u) - g_eax;
    GUEST_U32(s + 0x18u) = g_edx;
    guest_return(8);
}

int leaves_writes_ecx_c_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 16); }

/* 0x000D3C80: constructor, vtable 0x0023360C: +0x28 := *0x00225C3C, +0x2C
 * := *0x002269F0, +0x04, +0x20, +0x24, +0x30 := 0, byte +0x80 := 0. eax =
 * this. */
void leaves_glue_construct_23360c(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 0x28u) = GUEST_U32(0x00225C3Cu);
    GUEST_U32(d + 0x2Cu) = GUEST_U32(0x002269F0u);
    GUEST_U32(d) = 0x0023360Cu;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 0x20u) = 0;
    GUEST_U32(d + 0x24u) = 0;
    GUEST_U32(d + 0x30u) = 0;
    *GUEST(uint8_t, d + 0x80u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_ecx_81(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x81); }

/* 0x000B9170: *out (byte, argument 0) := whether this object is on the
 * chain from argument 1 through +0x0C. eax = out. ret 8. */
void leaves_glue_on_chain_c(void)
{
    uint32_t out = guest_arg(0), p = guest_arg(1);
    uint8_t r = 0;
    for (; p; p = GUEST_U32(p + 0x0Cu))
        if (p == g_ecx) {
            r = 1;
            break;
        }
    *GUEST(uint8_t, out) = r;
    g_eax = out;
    guest_return(8);
}

/* 0x000C2750: +0x2C and +0xEC := the argument. eax = it. ret 4. */
void leaves_glue_set_2c_ec(void)
{
    g_eax = g_edx = guest_arg(0);
    GUEST_U32(g_ecx + 0x2Cu) = g_eax;
    GUEST_U32(g_ecx + 0xECu) = g_eax;
    guest_return(4);
}

int leaves_writes_set_2c_ec(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xECu, 4);
}

/* 0x000C28D0: +0xE0/+0xE4/+0xE8 := the reciprocals of the matrix's
 * (argument) diagonal (+0x00, +0x14, +0x28), x87. The argument slot is
 * overwritten by +0xEC, which is stored back unchanged; eax = it. ret 4. */
void leaves_glue_inverse_scale(void)
{
    uint32_t s = g_ecx, m = guest_arg(0);
    double one = (double)CONST_225C28_F;
    float a = (float)x87_round(one / (double)*GUEST(float, m + 0x14u));
    float b = (float)x87_round(one / (double)*GUEST(float, m + 0x28u));
    float c = (float)x87_round(one / (double)*GUEST(float, m));
    g_edx = GUEST_U32(s + 0xECu);
    GUEST_U32(g_esp + 4u) = g_edx;
    *GUEST(float, s + 0xE0u) = c;
    *GUEST(float, s + 0xE4u) = a;
    *GUEST(float, s + 0xE8u) = b;
    GUEST_U32(s + 0xECu) = g_edx;
    g_eax = g_edx;
    guest_return(4);
}

int leaves_writes_ecx_e0_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xE0u, 16); }

/* ------------------------------------------------------------ batch 21 */

/* 0x000C8680 (cdecl): scale ten floats of a block (argument 1) by s
 * (argument 0) on the x87: +0x04 and +0x20..+0x48 (one row of three columns
 * at +0x20/+0x30/+0x40, +4 each row). eax = the block. */
void leaves_glue_scale_block_c8680(void)
{
    static const uint8_t offs[] = { 0x04, 0x20, 0x30, 0x40, 0x24, 0x34, 0x44, 0x28, 0x38, 0x48 };
    uint32_t m = guest_arg(1);
    for (unsigned i = 0; i < sizeof offs; i++) {
        float *p = GUEST(float, m + offs[i]);
        *p = (float)x87_round((double)*GUEST(float, g_esp + 4u) * *p);
    }
    g_eax = m;
    guest_return(0);
}

int leaves_writes_scale_block_c8680(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(1) + 4u, 4);
    return leaves_add_range(out, max, n, guest_arg(1) + 0x20u, 0x2C);
}

/* 0x000FBF90: move an item (argument) to the head of the intrusive list at
 * +0x44 -- the counterpart of list_move_to_tail (0x000FBFF0), same quirks.
 * eax = the list. ret 4. */
void leaves_glue_list_move_to_head(void)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, next, prev, first;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(e) = 0;
    GUEST_U32(e + 4u) = 0;
    GUEST_U32(e + 8u) = 0;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) - 1u;
    e = GUEST_U32(list + 0x0Cu) + item;
    first = GUEST_U32(list);
    prev = GUEST_U32(first + 4u);
    if (e) {
        GUEST_U32(e) = first;
        GUEST_U32(e + 4u) = prev;
        GUEST_U32(e + 8u) = item;
    }
    GUEST_U32(first + 4u) = e;
    GUEST_U32(prev) = e;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) + 1u;
    g_ecx = GUEST_U32(list + 0x10u);
    g_edx = first;
    g_eax = list;
    guest_return(4);
}

int leaves_writes_list_move_to_head(GuestRange *out, int max)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, e2 = e, next, prev, first, before;
    int n;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    first = prev == list ? next : GUEST_U32(list);
    before = first == next ? prev : GUEST_U32(first + 4u);
    n = leaves_add_range(out, max, 0, e, 12);
    n = leaves_add_range(out, max, n, prev, 4);
    n = leaves_add_range(out, max, n, next + 4u, 4);
    n = leaves_add_range(out, max, n, list, 0x14);
    n = leaves_add_range(out, max, n, e2, 12);
    n = leaves_add_range(out, max, n, first + 4u, 4);
    return leaves_add_range(out, max, n, before, 4);
}

/* 0x000B9350: constructor, vtable 0x0023109C, reference count (word +0x06)
 * 1, +0x08..+0x24 := the eight arguments. eax = this. ret 32. */
void leaves_glue_construct_23109c(void)
{
    uint32_t d = g_ecx;
    for (uint32_t i = 0; i < 8; i++)
        GUEST_U32(d + 8u + 4u * i) = guest_arg(i);
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d) = 0x0023109Cu;
    g_ecx = guest_arg(6);
    g_edx = guest_arg(7);
    g_eax = d;
    guest_return(32);
}

int leaves_writes_ecx_28b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x28); }

/* 0x000BB0F0: zero the slot holding the argument in the dword array
 * {data +0x60, count +0x64}; when absent, the dword just before the array
 * is zeroed (kept). eax = the index or -1. ret 4. */
static int32_t find_dword_60(uint32_t self, uint32_t v)
{
    int32_t n = (int32_t)GUEST_U32(self + 0x64u);
    uint32_t data = GUEST_U32(self + 0x60u);
    for (int32_t i = 0; i < n; i++)
        if (GUEST_U32(data + 4u * (uint32_t)i) == v)
            return i;
    return -1;
}

void leaves_glue_clear_dword_60(void)
{
    int32_t i = find_dword_60(g_ecx, guest_arg(0));
    uint32_t data = GUEST_U32(g_ecx + 0x60u);
    GUEST_U32(data + 4u * (uint32_t)i) = 0;
    if (i >= 0)
        g_ecx = data;
    else
        g_edx = data;
    g_eax = (uint32_t)i;
    guest_return(4);
}

int leaves_writes_clear_dword_60(GuestRange *out, int max)
{
    int32_t i = find_dword_60(g_ecx, guest_arg(0));
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x60u) + 4u * (uint32_t)i, 4);
}

/* 0x000DA800: the usable size of a block from its user pointer p
 * (argument): skip back over -1 padding dwords before p to the header end
 * h, and return the size field at h - 8, adjusted by the padding (size -
 * p + h). 0 for a null p. ret 4. */
void leaves_glue_block_usable_size(void)
{
    uint32_t p = guest_arg(0), h;
    g_edx = p;
    if (!p) {
        g_eax = 0;
        guest_return(4);
        return;
    }
    h = p;
    if (GUEST_U32(p - 4u) == 0xFFFFFFFFu) {
        h = p - 4u;
        while (GUEST_U32(h - 4u) == 0xFFFFFFFFu)
            h -= 4u;
    }
    g_ecx = h;
    g_eax = GUEST_U32(h - 8u) - p + h;
    guest_return(4);
}

/* 0x000E63C0: take a free handle for an object (ecx): pop an index from the
 * free stack (count 0x00251A28, 16-bit indices at 0x0027DF30), set the
 * entry's object, clear its other fields, return the index | 0x4000. ax =
 * 0xFFFF when none is free (eax was 0). */
void leaves_glue_handle_alloc(void)
{
    uint32_t n = GUEST_U32(0x00251A28u);
    if (!n) {
        g_eax = 0xFFFFu;
        guest_return(0);
        return;
    }
    n--;
    GUEST_U32(0x00251A28u) = n;
    {
        int32_t idx = *GUEST(int16_t, 0x0027DF30u + 2u * n);
        uint32_t e = 0x0027E738u + 20u * (uint32_t)idx;
        GUEST_U32(e + 0x0Cu) = g_ecx;
        GUEST_U32(e + 8u) = 0;
        GUEST_U32(e + 4u) = 0;
        GUEST_U32(e + 0x10u) = 0;
        g_edx = e;
        g_eax = (uint32_t)idx | 0x4000u;
    }
    guest_return(0);
}

int leaves_writes_handle_alloc(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(0x00251A28u);
    int k = leaves_add_range(out, max, 0, 0x00251A28u, 4);
    if (n) {
        int32_t idx = *GUEST(int16_t, 0x0027DF30u + 2u * (n - 1u));
        k = leaves_add_range(out, max, k, 0x0027E738u + 20u * (uint32_t)idx + 4u, 16);
    }
    return k;
}

/* 0x0010EDC0: the shorter way round between two angles a, b (arguments):
 * with hi/lo the larger/smaller (lo = a when a <= b or unordered), d =
 * hi - lo is stored over argument 1 as a float, r = (K - hi) + lo stays on
 * the x87 (K = the period at 0x0022897C); returns d when d < r, else r.
 * ST0. ret 8. */
void leaves_glue_angle_gap(void)
{
    double a = *GUEST(float, g_esp + 4u), b = *GUEST(float, g_esp + 8u);
    double hi, lo, r, res;
    float d;
    uint16_t cc, sw;
    cc = x87_compare(a, b);
    if (cc & (X87_C0 | X87_C3)) {
        hi = b;
        lo = a;
    } else {
        hi = a;
        lo = b;
    }
    d = (float)x87_round(hi - lo);
    *GUEST(float, g_esp + 8u) = d;
    r = x87_round(x87_round((double)*GUEST(float, 0x0022897Cu) - hi) + lo);
    g_fp_top = (g_fp_top + 7) & 7;          /* r is on the stack at the compare */
    g_fp_stack[g_fp_top] = r;
    cc = x87_compare((double)d, r);
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    res = ((cc & (X87_C0 | X87_C2)) == X87_C0) ? (double)d : r;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
    guest_return_st0(res);
}


/* 0x000D99E0: grow a span {.., lo +0x08, hi +0x0C} by a freed block (p, n;
 * arguments) adjacent to it: lo -= n when p is exactly n below lo, then
 * hi += n when p is hi. eax = hi as left; untouched for p == 0 or n == 0.
 * ret 8. */
void leaves_glue_span_absorb(void)
{
    uint32_t s = g_ecx, p = guest_arg(0), n = guest_arg(1);
    g_edx = p;
    if (p && n) {
        g_eax = GUEST_U32(s + 8u) - n;
        if (p == g_eax)
            GUEST_U32(s + 8u) = g_eax;
        g_eax = GUEST_U32(s + 0x0Cu);
        if (p == g_eax) {
            g_eax += n;
            GUEST_U32(s + 0x0Cu) = g_eax;
        }
    }
    guest_return(8);
}

/* 0x000C8210: scale the three rows at this by the first component of the
 * vector (argument), all four lanes, SSE single; the component re-read per
 * row. eax = the vector. ret 4. */
void leaves_glue_scale_rows_by_x(void)
{
    uint32_t m = g_ecx, v = guest_arg(0);
    for (uint32_t k = 0; k < 3; k++) {
        float s = *GUEST(float, v), r[4];
        const float *row = GUEST(const float, m + 16u * k);
        for (int i = 0; i < 4; i++)
            r[i] = s * row[i];
        memcpy(GUEST(float, m + 16u * k), r, sizeof r);
    }
    g_eax = v;
    guest_return(4);
}

/* ------------------------------------------------------------ batch 22 */

/* 0x0011D260: default constructor, vtable 0x00236B94: +0x04, +0x08 and
 * +0x1C..+0x3C := 0, byte +0x40 := 1 (+0x0C..+0x18 untouched). eax = this. */
void leaves_glue_construct_236b94(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0x00236B94u;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    for (uint32_t off = 0x1C; off <= 0x3Cu; off += 4u)
        GUEST_U32(d + off) = 0;
    *GUEST(uint8_t, d + 0x40u) = 1;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_ecx_41(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x41); }

/* 0x000D9A10: +0x08 when the byte argument is set, else +0x0C. ret 4. */
void leaves_glue_pick_8_or_c(void)
{
    g_eax = GUEST_U32(g_ecx + (*GUEST(uint8_t, g_esp + 4u) ? 8u : 0x0Cu));
    guest_return(4);
}

/* 0x000FA450: constructor with an owner (argument, at +0x0C): an empty
 * list head at +0x00 {self, self, 0}; +0x10..+0x24 := 0; 1.0 at +0x28,
 * +0x34, +0x3C, +0x44, +0x4C and 0 at +0x2C, +0x30, +0x38, +0x40, +0x48;
 * +0x50..+0x6C := 0. eax = this. ret 4. */
void leaves_glue_construct_fa450(void)
{
    uint32_t d = g_ecx, one = GUEST_U32(CONST_ONE_VA);
    GUEST_U32(d + 0x0Cu) = guest_arg(0);
    GUEST_U32(d) = d;
    GUEST_U32(d + 4u) = d;
    GUEST_U32(d + 8u) = 0;
    for (uint32_t off = 0x10; off <= 0x24u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x28u) = one;
    GUEST_U32(d + 0x2Cu) = 0;
    GUEST_U32(d + 0x30u) = 0;
    for (uint32_t off = 0x34; off <= 0x4Cu; off += 8u) {
        GUEST_U32(d + off) = one;
        if (off < 0x4Cu)
            GUEST_U32(d + off + 4u) = 0;
    }
    for (uint32_t off = 0x50; off <= 0x6Cu; off += 4u)
        GUEST_U32(d + off) = 0;
    g_eax = d;
    g_ecx = d + 0x48u;
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_70(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x70); }

/* 0x000B9B90: strlen (cdecl). */
void leaves_glue_strlen_b9b90(void)
{
    uint32_t p = guest_arg(0), q = p;
    while (*GUEST(uint8_t, q))
        q++;
    g_ecx &= ~0xFFu;
    g_edx = p + 1u;
    g_eax = q - p;
    guest_return(0);
}

/* 0x00117FD0: append an item (argument 1) to the intrusive list this is
 * (see list_append, 0x000F35B0) and store the link in *out (argument 0).
 * eax = out. ret 8. */
void leaves_glue_list_append_out(void)
{
    uint32_t list = g_ecx, out = guest_arg(0), item = guest_arg(1);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, tail = GUEST_U32(list + 4u);
    if (e) {
        GUEST_U32(e) = list;
        GUEST_U32(e + 4u) = tail;
        GUEST_U32(e + 8u) = item;
    }
    GUEST_U32(list + 4u) = e;
    GUEST_U32(tail) = e;
    GUEST_U32(list + 0x10u) = GUEST_U32(list + 0x10u) + 1u;
    GUEST_U32(out) = e;
    g_edx = e;
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_append_out(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(1);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = leaves_add_range(out, max, n, e, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000C2280: attach a source (argument) at +0xC0; when it is non-null copy
 * its +0x0C, +0x20..+0x2F (then +0x2C := 0), +0x70..+0x7F and +0x60..+0x6F.
 * eax = the source. ret 4. */
void leaves_glue_attach_source_c0(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    GUEST_U32(d + 0xC0u) = s;
    if (s) {
        g_edx = GUEST_U32(s + 0x0Cu);
        GUEST_U32(d + 0x0Cu) = g_edx;
        copy_dwords(d + 0x20u, s + 0x20u, 4);
        GUEST_U32(d + 0x2Cu) = 0;
        copy_dwords(d + 0x70u, s + 0x70u, 4);
        copy_dwords(d + 0x60u, s + 0x60u, 4);
    }
    g_eax = s;
    guest_return(4);
}

int leaves_writes_attach_source_c0(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0xC0u, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x20u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0x60u, 32);
}

/* 0x000AB300 */
void leaves_glue_is_one_of_four_ids_c(void)
{
    static const uint32_t ids[] = { 0x0634F863u, 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 4);
}

/* 0x000C7970: fill a 4-dword layout descriptor (argument) for n = +0x94
 * entries: {n * 48 + 0x80, (n + 2) * 48, n * 4 + 0x2C, n + 2}, and for
 * n >= 2 the last three grow by 0x20, 4 and 1. eax = the descriptor.
 * ret 4. */
void leaves_glue_layout_desc(void)
{
    uint32_t o = guest_arg(0), n = GUEST_U32(g_ecx + 0x94u);
    uint32_t b = (n + 2u) * 48u, c = n * 4u + 0x2Cu, d = n + 2u;
    GUEST_U32(o) = 0;
    GUEST_U32(o + 4u) = 0;
    GUEST_U32(o + 12u) = 0;
    GUEST_U32(o + 8u) = 0x18u;
    GUEST_U32(o) = n * 48u + 0x80u;
    if ((int32_t)n >= 2) {
        b += 0x20u;
        c += 4u;
        d += 1u;
    }
    GUEST_U32(o + 4u) = b;
    GUEST_U32(o + 8u) = c;
    GUEST_U32(o + 12u) = d;
    g_ecx = n;
    g_edx = d;
    g_eax = o;
    guest_return(4);
}

/* 0x00121C70: default constructor, vtable 0x00236FA8, +0x04 := 0. eax =
 * this. */
void leaves_glue_construct_236fa8(void)
{
    GUEST_U32(g_ecx) = 0x00236FA8u;
    GUEST_U32(g_ecx + 4u) = 0;
    g_eax = g_ecx;
    guest_return(0);
}

/* ------------------------------------------------------------ batch 23 */

/* 0x000B9BF0: memset (cdecl; dst, c, n): n / 4 dwords then n % 4 bytes.
 * eax = c replicated into all four bytes (not dst). */
void leaves_glue_memset_b9bf0(void)
{
    uint32_t dst = guest_arg(0), n = guest_arg(2);
    uint8_t c = *GUEST(uint8_t, g_esp + 8u);
    for (uint32_t i = 0; i < n; i++)
        *GUEST(uint8_t, dst + i) = c;
    g_eax = c * 0x01010101u;
    g_ecx = 0;
    g_edx = n;
    guest_return(0);
}

int leaves_writes_memset_b9bf0(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return n ? leaves_add_range(out, max, 0, guest_arg(0), n) : 0;
}

/* 0x0007DED0: set the float +0x10 of the 0x70-byte record idx (argument 1)
 * to v (argument 0) in the record array of the +0x28 object (its +0x08),
 * and, when +0x2FC is set, in the one reached through +0x2EC -> +0x28 too.
 * The value goes through an x87 load/store. eax = the +0x28 array. ret 8. */
static uint32_t rec70_alt_array(uint32_t s)
{
    return GUEST_U32(s + 0x2FCu) ? GUEST_U32(GUEST_U32(GUEST_U32(s + 0x2ECu) + 0x28u) + 8u) : 0u;
}

void leaves_glue_set_rec70_10(void)
{
    uint32_t s = g_ecx, idx = guest_arg(1), a = rec70_alt_array(s);
    g_edx = idx;
    if (a)
        *GUEST(float, idx * 0x70u + a + 0x10u) = x87_float_copy(*GUEST(float, g_esp + 4u));
    g_ecx = GUEST_U32(s + 0x28u);
    g_eax = GUEST_U32(g_ecx + 8u);
    if (g_eax) {
        g_edx = idx * 0x70u;
        *GUEST(float, g_edx + g_eax + 0x10u) = x87_float_copy(*GUEST(float, g_esp + 4u));
    }
    guest_return(8);
}

int leaves_writes_set_rec70_10(GuestRange *out, int max)
{
    uint32_t idx = guest_arg(1), a = rec70_alt_array(g_ecx), b = GUEST_U32(GUEST_U32(g_ecx + 0x28u) + 8u);
    int n = 0;
    if (a)
        n = leaves_add_range(out, max, n, idx * 0x70u + a + 0x10u, 4);
    if (b)
        n = leaves_add_range(out, max, n, idx * 0x70u + b + 0x10u, 4);
    return n;
}

/* 0x0003A4B0: constructor, vtable 0x00228A40: +0x04 := *argument 0,
 * +0x08 := *argument 1. eax = this. ret 8. */
void leaves_glue_construct_228a40(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0x00228A40u;
    GUEST_U32(d + 4u) = GUEST_U32(guest_arg(0));
    g_ecx = guest_arg(1);
    g_edx = GUEST_U32(g_ecx);
    GUEST_U32(d + 8u) = g_edx;
    g_eax = d;
    guest_return(8);
}

int leaves_writes_ecx_12c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

/* 0x0003A4F0: constructor, vtable 0x00228A50: +0x04 := *argument. eax =
 * this. ret 4. */
void leaves_glue_construct_228a50(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0x00228A50u;
    g_ecx = guest_arg(0);
    g_edx = GUEST_U32(g_ecx);
    GUEST_U32(d + 4u) = g_edx;
    g_eax = d;
    guest_return(4);
}

/* 0x0003A320: default constructor, vtable 0x00226F44: +0x04..+0x0C := 0,
 * byte +0x10 := 0. eax = this. */
void leaves_glue_construct_226f44(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0x00226F44u;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    *GUEST(uint8_t, d + 0x10u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

/* 0x00087F30 */
void leaves_glue_is_one_of_five_ids_b(void)
{
    static const uint32_t ids[] = { 0x684CEB37u, 0xF6A6AE70u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}

/* 0x000C0660: constructor from a descriptor (argument), vtable 0x00231B10,
 * reference count 1: +0x08..+0x20 zero but +0x10 := -1; +0x24 := 2; +0x2C
 * := this; three 0x80000000 sentinels at +0x38, +0x44, +0x50 (the dwords
 * between zero), and at +0x88 (+0x80, +0x84 zero); +0x60..+0x7F := the
 * descriptor's +0x20..+0x3F; +0x28 := its +0x00. eax = this. ret 4. */
void leaves_glue_construct_231b10(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    *GUEST(uint16_t, d + 6u) = 1;
    for (uint32_t off = 8; off <= 0x50u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x10u) = 0xFFFFFFFFu;
    GUEST_U32(d + 0x24u) = 2;
    GUEST_U32(d + 0x38u) = 0x80000000u;
    GUEST_U32(d + 0x44u) = 0x80000000u;
    GUEST_U32(d + 0x50u) = 0x80000000u;
    GUEST_U32(d + 0x2Cu) = d;
    GUEST_U32(d) = 0x00231B10u;
    GUEST_U32(d + 0x80u) = 0;
    GUEST_U32(d + 0x84u) = 0;
    GUEST_U32(d + 0x88u) = 0x80000000u;
    copy_dwords(d + 0x60u, s + 0x20u, 8);
    g_ecx = GUEST_U32(s);
    GUEST_U32(d + 0x28u) = g_ecx;
    g_edx = 0x80000000u;
    g_eax = d;
    guest_return(4);
}

int leaves_writes_ecx_8c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x8C); }

/* 0x0004B120: set a 16-byte value (argument): into the +0x10 object's
 * +0x38 (setting bit 1 of its +0x4C) when the +0x0C object's +0x04 is set,
 * else into the +0x3C object's +0x40. eax = the destination object (+0x40
 * in the second case). ret 4. */
void leaves_glue_set_vec_4b120(void)
{
    uint32_t s = g_ecx, v = guest_arg(0), o;
    if (GUEST_U32(GUEST_U32(s + 0x0Cu) + 4u)) {
        o = GUEST_U32(s + 0x10u);
        copy_dwords(o + 0x38u, v, 4);
        GUEST_U32(o + 0x4Cu) |= 2u;
    } else {
        o = GUEST_U32(s + 0x3Cu) + 0x40u;
        copy_dwords(o, v, 4);
    }
    g_edx = GUEST_U32(v + 8u);
    g_ecx = GUEST_U32(v + 0x0Cu);
    g_eax = o;
    guest_return(4);
}

int leaves_writes_set_vec_4b120(GuestRange *out, int max)
{
    uint32_t s = g_ecx;
    if (GUEST_U32(GUEST_U32(s + 0x0Cu) + 4u))
        return leaves_add_range(out, max, 0, GUEST_U32(s + 0x10u) + 0x38u, 0x18);
    return leaves_add_range(out, max, 0, GUEST_U32(s + 0x3Cu) + 0x40u, 16);
}

/* 0x000C05D0: constructor (parent, arg; arguments), vtable 0x002315F0,
 * reference count 1: +0x0C := parent, +0x24 := arg, +0x10 := -1, +0x2C :=
 * this, +0x38 := 0x80000000, the other dwords +0x08..+0x34 zero; the
 * parent's count goes up when there is one. eax = this. ret 8. */
void leaves_glue_construct_2315f0(void)
{
    uint32_t d = g_ecx, parent = guest_arg(0);
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d) = 0x002315F0u;
    for (uint32_t off = 8; off <= 0x34u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x0Cu) = parent;
    GUEST_U32(d + 0x10u) = 0xFFFFFFFFu;
    GUEST_U32(d + 0x24u) = guest_arg(1);
    GUEST_U32(d + 0x38u) = 0x80000000u;
    GUEST_U32(d + 0x2Cu) = d;
    if (parent)
        *GUEST(uint16_t, parent + 6u) = (uint16_t)(*GUEST(uint16_t, parent + 6u) + 1u);
    g_eax = d;
    g_ecx = 0;
    g_edx = parent;
    guest_return(8);
}

int leaves_writes_construct_2315f0(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x3C);
    if (guest_arg(0))
        n = leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
    return n;
}

/* ------------------------------------------------------------ batch 24 */

/* 0x0011EEA0: bytes +0x12D, +0x12C and dwords +0x114, +0x118 := 0. eax =
 * 0. (reset_114, 0x001161B0, without +0x130.) */
void leaves_glue_reset_114b(void)
{
    uint32_t s = g_ecx;
    *GUEST(uint8_t, s + 0x12Du) = 0;
    *GUEST(uint8_t, s + 0x12Cu) = 0;
    GUEST_U32(s + 0x114u) = 0;
    GUEST_U32(s + 0x118u) = 0;
    g_eax = 0;
    guest_return(0);
}

/* 0x00070840: in the list at +0x60 (payload at node +0x08) find the first
 * payload whose +0x44 matches the key object's (argument 0) +0x40. With
 * the byte argument 1 set, that payload counts only if its +0x48 is 1 --
 * otherwise the search ends with 0 (it does not go on). ret 8. */
void leaves_glue_list_60_find(void)
{
    uint32_t head = g_ecx + 0x60u, r = 0;
    uint32_t n = GUEST_U32(head);
    if (n != head) {
        uint32_t key = GUEST_U32(guest_arg(0) + 0x40u);
        for (; n != head; n = GUEST_U32(n)) {
            uint32_t p = GUEST_U32(n + 8u);
            if (GUEST_U32(p + 0x44u) == key) {
                if (!*GUEST(uint8_t, g_esp + 8u) || GUEST_U32(p + 0x48u) == 1u)
                    r = p;
                break;
            }
        }
    }
    g_eax = r;
    guest_return(8);
}

/* 0x000D7CB0: a cubic in t = x * +0x10 (x the argument): ((c0 t + c1) t +
 * c2) t + c3 with c0..c3 at +0x00..+0x0C, x87, rounded each step. ST0.
 * ret 4. */
void leaves_glue_cubic_d7cb0(void)
{
    const float *c = GUEST(const float, g_ecx);
    double t = x87_round((double)*GUEST(float, g_esp + 4u) * c[4]);
    double r = x87_round(x87_round(t * c[0]) + c[1]);
    r = x87_round(x87_round(r * t) + c[2]);
    r = x87_round(x87_round(r * t) + c[3]);
    guest_return(4);
    guest_return_st0(r);
}

/* 0x000FBD60: in the list at +0x44 (payload at node +0x08) the payload
 * whose +0x2C is the argument, or 0. ret 4. */
void leaves_glue_list_44_find_2c(void)
{
    uint32_t head = g_ecx + 0x44u, key = guest_arg(0), r = 0;
    for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n)) {
        uint32_t p = GUEST_U32(n + 8u);
        if (GUEST_U32(p + 0x2Cu) == key) {
            r = p;
            break;
        }
    }
    g_eax = r;
    guest_return(4);
}

/* 0x00021380: wrap x (argument) against the bound K at 0x002276E0 by the
 * period P at 0x00245208: while x < K add P, then while x > K subtract P
 * (a NaN passes through). x87, rounded each step. ST0. ret 4. */
void leaves_glue_wrap_21380(void)
{
    double x = *GUEST(float, g_esp + 4u);
    double k = *GUEST(float, 0x002276E0u), p = *GUEST(float, 0x00245208u);
    uint16_t sw;
    g_fp_top = (g_fp_top + 7) & 7;           /* x is on the stack at every compare */
    while ((x87_compare(x, k) & (X87_C0 | X87_C2)) == X87_C0)
        x = x87_round(x + p);
    while (!(x87_compare(x, k) & (X87_C0 | X87_C3)))
        x = x87_round(x - p);
    g_fp_stack[g_fp_top] = x;
    x87_compare(x, k);
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
    guest_return_st0(x);
}

/* 0x000E33D0: insert into an open-addressed table {mask +0x00, entries
 * +0x04 (8 bytes: key, value), slot marks +0x08, count +0x0C}: from
 * *key & mask probe forward to the first slot whose mark is non-zero (the
 * free marker), clear the mark, count + 1, store {*key, *value} in the
 * entry and *out := it (or 0 when the entry address is 0). eax = out.
 * ret 12. */
static uint32_t probe_free_slot(uint32_t self, uint32_t key)
{
    uint32_t mask = GUEST_U32(self), marks = GUEST_U32(self + 8u), i = key & mask;
    while (GUEST_U32(marks + 4u * i) == 0)
        i = (i + 1u) & mask;
    return i;
}

void leaves_glue_hash_insert(void)
{
    uint32_t self = g_ecx, out = guest_arg(0), kp = guest_arg(1), vp = guest_arg(2);
    uint32_t i = probe_free_slot(self, GUEST_U32(kp)), e;
    GUEST_U32(self + 0x0Cu) = GUEST_U32(self + 0x0Cu) + 1u;
    GUEST_U32(GUEST_U32(self + 8u) + 4u * i) = 0;
    e = GUEST_U32(self + 4u) + i * 8u;
    if (e) {
        GUEST_U32(e) = GUEST_U32(kp);
        g_edx = GUEST_U32(vp);
        GUEST_U32(e + 4u) = g_edx;
    }
    GUEST_U32(out) = e;
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int leaves_writes_hash_insert(GuestRange *out, int max)
{
    uint32_t self = g_ecx, i = probe_free_slot(self, GUEST_U32(guest_arg(1)));
    uint32_t e = GUEST_U32(self + 4u) + i * 8u;
    int n = leaves_add_range(out, max, 0, self + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, GUEST_U32(self + 8u) + 4u * i, 4);
    if (e)
        n = leaves_add_range(out, max, n, e, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000DB5E0: when the mode (+0x1A28) is 0x16: bit 1 of +0x4A30, and the
 * two handlers +0x1C/+0x20 := 0x000DB450/0x000DB150. eax untouched.
 * ret 4. */
void leaves_glue_mode16_handlers(void)
{
    uint32_t s = g_ecx;
    if (GUEST_U32(s + 0x1A28u) == 0x16u) {
        GUEST_U32(s + 0x4A30u) |= 2u;
        GUEST_U32(s + 0x1Cu) = 0x000DB450u;
        GUEST_U32(s + 0x20u) = 0x000DB150u;
    }
    guest_return(4);
}

int leaves_writes_mode16_handlers(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x4A30u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0x1Cu, 8);
}

/* 0x0011D740: words +0xC4, +0xC6, +0xC8 := 1, +0xCA := 0, bit 2 of +0xD0
 * cleared. eax = 1. */
void leaves_glue_reset_c4(void)
{
    uint32_t s = g_ecx;
    *GUEST(uint16_t, s + 0xC8u) = 1;
    *GUEST(uint16_t, s + 0xC6u) = 1;
    *GUEST(uint16_t, s + 0xC4u) = 1;
    *GUEST(uint16_t, s + 0xCAu) = 0;
    GUEST_U32(s + 0xD0u) &= ~4u;
    g_eax = 1;
    guest_return(0);
}

int leaves_writes_ecx_c4_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xC4u, 16); }

/* 0x00188840: constructor (name, parent; arguments): base vtable
 * 0x0023DFE4 then 0x0023E03C, reference count 1, +0x08 := 2; +0x0C := the
 * shared string *name, whose reference count (at string - 4) goes up; the
 * live-object counter at 0x00270ABC goes up and +0x10 := 0x00270AC0;
 * +0x14 := parent (its count up when there is one); +0x18, +0x1C := 0,
 * +0x20 := 0x80000000. eax = this. ret 8. */
void leaves_glue_construct_23e03c(void)
{
    uint32_t d = g_ecx, str = GUEST_U32(guest_arg(0)), parent = guest_arg(1);
    GUEST_U32(d) = 0x0023DFE4u;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = 2;
    GUEST_U32(str - 4u) = GUEST_U32(str - 4u) + 1u;
    GUEST_U32(d + 0x0Cu) = str;
    GUEST_U32(d) = 0x0023E03Cu;
    GUEST_U32(0x00270ABCu) = GUEST_U32(0x00270ABCu) + 1u;
    GUEST_U32(d + 0x10u) = 0x00270AC0u;
    GUEST_U32(d + 0x14u) = parent;
    GUEST_U32(d + 0x18u) = 0;
    GUEST_U32(d + 0x1Cu) = 0;
    GUEST_U32(d + 0x20u) = 0x80000000u;
    if (parent)
        *GUEST(uint16_t, parent + 6u) = (uint16_t)(*GUEST(uint16_t, parent + 6u) + 1u);
    g_eax = d;
    g_ecx = parent;
    g_edx = 0;
    guest_return(8);
}

int leaves_writes_construct_23e03c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x24);
    n = leaves_add_range(out, max, n, GUEST_U32(guest_arg(0)) - 4u, 4);
    n = leaves_add_range(out, max, n, 0x00270ABCu, 4);
    if (guest_arg(1))
        n = leaves_add_range(out, max, n, guest_arg(1) + 6u, 2);
    return n;
}

/* ------------------------------------------------------------ batch 25 */

/* 0x000B9C20: *out (byte, argument 0) := whether the C string (argument 1)
 * is a prefix of this shared string (data +0x00, length at data - 0x0C,
 * compared signed). An empty prefix matches. eax = out. ret 8. */
void leaves_glue_string_starts_with(void)
{
    uint32_t out = guest_arg(0), p = guest_arg(1);
    uint8_t r = 1;
    if (*GUEST(uint8_t, p)) {
        uint32_t s = GUEST_U32(g_ecx);
        int32_t len = (int32_t)GUEST_U32(s - 0x0Cu), i = 0;
        for (;;) {
            if (i >= len || *GUEST(uint8_t, s + (uint32_t)i) != *GUEST(uint8_t, p + (uint32_t)i)) {
                r = 0;
                break;
            }
            i++;
            if (!*GUEST(uint8_t, p + (uint32_t)i))
                break;
        }
    }
    *GUEST(uint8_t, out) = r;
    g_eax = out;
    guest_return(8);
}

/* 0x000D7870: copy three 12-byte rows (16 bytes apart) from the argument:
 * +0x00..+0x08, +0x10..+0x18, +0x20..+0x28. eax = this. ret 4. */
void leaves_glue_copy_rows3x3(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    for (uint32_t r = 0; r < 3; r++)
        copy_dwords(d + 16u * r, s + 16u * r, 3);
    g_edx = GUEST_U32(s + 0x24u);
    g_ecx = GUEST_U32(s + 0x28u);
    g_eax = d;
    guest_return(4);
}

/* 0x0011D500: constructor, vtable 0x00236BCC, +0x04 := the argument. eax
 * = this. ret 4. */
void leaves_glue_construct_236bcc(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);
    GUEST_U32(d) = 0x00236BCCu;
    GUEST_U32(d + 4u) = g_ecx;
    g_eax = d;
    guest_return(4);
}

/* 0x001163B0: release an object (argument): unlink it from the live list
 * (head +0x04, next pointer at +0xC0) and push it on the free list (+0x08),
 * count +0x10 up. Not found: eax = 0. A null object returns with eax
 * untouched; an empty list with eax = 0. eax = the object. ret 4. */
static uint32_t live_list_prev(uint32_t self, uint32_t obj, int *found)
{
    uint32_t prev = 0;
    *found = 0;
    for (uint32_t p = GUEST_U32(self + 4u); p; prev = p, p = GUEST_U32(p + 0xC0u))
        if (p == obj) {
            *found = 1;
            break;
        }
    return prev;
}

void leaves_glue_release_to_free_list(void)
{
    uint32_t self = g_ecx, obj = guest_arg(0), prev;
    int found;
    if (!obj) {
        guest_return(4);
        return;
    }
    prev = live_list_prev(self, obj, &found);
    if (!found) {
        g_eax = 0;
        g_edx = prev;
        guest_return(4);
        return;
    }
    if (prev)
        GUEST_U32(prev + 0xC0u) = GUEST_U32(obj + 0xC0u);
    else
        GUEST_U32(self + 4u) = GUEST_U32(obj + 0xC0u);
    g_edx = GUEST_U32(self + 8u);
    GUEST_U32(obj + 0xC0u) = g_edx;
    GUEST_U32(self + 8u) = obj;
    GUEST_U32(self + 0x10u) = GUEST_U32(self + 0x10u) + 1u;
    g_eax = obj;
    guest_return(4);
}

int leaves_writes_release_to_free_list(GuestRange *out, int max)
{
    uint32_t obj = guest_arg(0), prev;
    int found, n;
    if (!obj)
        return 0;
    prev = live_list_prev(g_ecx, obj, &found);
    if (!found)
        return 0;
    n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    n = leaves_add_range(out, max, n, obj + 0xC0u, 4);
    if (prev)
        n = leaves_add_range(out, max, n, prev + 0xC0u, 4);
    return n;
}

/* 0x00116B50: unlink a node (argument 1) from this list (count +0x10),
 * zero its three link dwords, *out (argument 0) := its old next. eax =
 * out. ret 8. */
void leaves_glue_list_unlink_out(void)
{
    uint32_t out = guest_arg(0), node = guest_arg(1);
    uint32_t next = GUEST_U32(node), prev = GUEST_U32(node + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(node) = 0;
    GUEST_U32(node + 4u) = 0;
    GUEST_U32(node + 8u) = 0;
    GUEST_U32(g_ecx + 0x10u) = GUEST_U32(g_ecx + 0x10u) - 1u;
    GUEST_U32(out) = next;
    g_edx = next;
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_unlink_out(GuestRange *out, int max)
{
    uint32_t node = guest_arg(1);
    int n = leaves_add_range(out, max, 0, node, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x10u, 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000E7AC0: default constructor, vtable 0x002348F0: +0x04..+0x0C := 0,
 * +0x10 := 3, word +0x18 := 0, +0x20, +0x24 := 0. eax = this. */
void leaves_glue_construct_2348f0(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 3;
    *GUEST(uint16_t, d + 0x18u) = 0;
    GUEST_U32(d) = 0x002348F0u;
    GUEST_U32(d + 0x20u) = 0;
    GUEST_U32(d + 0x24u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

/* 0x00146070: {0, 0, 0x80000000}. eax = this. */
void leaves_glue_init_empty_sentinel(void)
{
    GUEST_U32(g_ecx) = 0;
    GUEST_U32(g_ecx + 4u) = 0;
    GUEST_U32(g_ecx + 8u) = 0x80000000u;
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x000FF340: push {+0x00, argument} onto the 10-entry stack of 12-byte
 * records at +0x180 (count +0x17C). Returns the record, or 0 when full.
 * ret 4. */
void leaves_glue_push_rec12(void)
{
    uint32_t s = g_ecx, n = GUEST_U32(s + 0x17Cu);
    if (n >= 10u) {
        g_eax = 0;
        guest_return(4);
        return;
    }
    GUEST_U32(s + 0x180u + n * 12u) = GUEST_U32(s);
    GUEST_U32(s + 0x184u + n * 12u) = guest_arg(0);
    GUEST_U32(s + 0x17Cu) = n + 1u;
    g_edx = n + 1u;
    g_eax = s + 0x180u + n * 12u;
    guest_return(4);
}

int leaves_writes_push_rec12(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x17Cu);
    if (n >= 10u)
        return 0;
    return leaves_add_range(out, max, 0, g_ecx + 0x17Cu, 4u + n * 12u + 8u);
}

/* 0x0002E9D0 */
void leaves_glue_is_one_of_eight_ids(void)
{
    static const uint32_t ids[] = { 0x6B967D94u, 0x23E82F44u, 0x020AE7D2u, 0x09768C99u,
                                    0x3EAB94DEu, 0x7DAC3C5Au, 0x9F0255D3u, 0xF74BA7A2u };
    glue_id_in_set(ids, 8);
}

/* ------------------------------------------------------------ batch 26 */

/* 0x0007DCD0: 1 << i for the id (ecx) at index i of the 8-entry table at
 * 0x0022C85C; not listed: al = 0 over the id's upper bytes. */
void leaves_glue_id_bit_22c85c(void)
{
    uint32_t id = g_ecx;
    for (uint32_t i = 0; i < 8; i++)
        if (GUEST_U32(0x0022C85Cu + 4u * i) == id) {
            g_ecx = i;
            g_eax = 1u << i;
            guest_return(0);
            return;
        }
    g_ecx = 8;
    g_eax = id & ~0xFFu;
    guest_return(0);
}

/* 0x000B8830: quaternion from an axis (argument 0, 16 bytes) and an angle
 * (argument 1): a = angle * the constant at 0x00225C3C (x87); the four
 * lanes := axis * (float)sin a (SSE), then w (+0x0C) := (float)cos a.
 * eax = the axis. ret 8. */
void leaves_glue_quat_from_axis_angle(void)
{
    uint32_t q = g_ecx, axis = guest_arg(0);
    double a = x87_round((double)*GUEST(float, g_esp + 8u) * *GUEST(float, 0x00225C3Cu));
    float s = (float)x87_fsin(a), r[4];
    const float *v = GUEST(const float, axis);
    for (int i = 0; i < 4; i++)
        r[i] = s * v[i];
    memcpy(GUEST(float, q), r, sizeof r);
    *GUEST(float, q + 0x0Cu) = (float)x87_fcos(a);
    g_eax = axis;
    guest_return(8);
}

/* 0x000D9F90: +0x04 != 0. */
void leaves_glue_nonzero_04(void)
{
    g_edx = GUEST_U32(g_ecx + 4u);
    g_eax = g_edx != 0;
    guest_return(0);
}

/* 0x000DA4A0: take the pair {+0x04, +0x08} into *a, *b (arguments 0, 1;
 * argument 2 unused) and clear it; al = 1. An empty pair (+0x04 == 0):
 * eax = 0. ret 12. */
void leaves_glue_take_pair_4(void)
{
    uint32_t s = g_ecx, first = GUEST_U32(s + 4u);
    g_edx = 0;
    if (!first) {
        g_eax = 0;
        guest_return(12);
        return;
    }
    GUEST_U32(guest_arg(0)) = first;
    g_eax = GUEST_U32(s + 8u);
    GUEST_U32(guest_arg(1)) = g_eax;
    GUEST_U32(s + 4u) = 0;
    GUEST_U32(s + 8u) = 0;
    g_eax = (g_eax & ~0xFFu) | 1u;
    guest_return(12);
}

int leaves_writes_take_pair_4(GuestRange *out, int max)
{
    int n;
    if (!GUEST_U32(g_ecx + 4u))
        return 0;
    n = leaves_add_range(out, max, 0, guest_arg(0), 4);
    n = leaves_add_range(out, max, n, guest_arg(1), 4);
    return leaves_add_range(out, max, n, g_ecx + 4u, 8);
}

/* 0x000DED30: find the payload of the list at +0x13AC whose +0x120 is the
 * key (argument); mark it (+0x04 := 4) and every payload of the list at
 * +0x19D8 with +0x04 == key and +0x00 == 0 (+0x00 := 4). Returns the
 * found payload, or 0. ret 4. */
static uint32_t list_13ac_find(uint32_t s, uint32_t key)
{
    uint32_t head = s + 0x13ACu;
    for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n))
        if (GUEST_U32(GUEST_U32(n + 8u) + 0x120u) == key)
            return GUEST_U32(n + 8u);
    return 0;
}

void leaves_glue_mark_by_key_13ac(void)
{
    uint32_t s = g_ecx, key = guest_arg(0), p = list_13ac_find(s, key);
    if (p) {
        uint32_t head = s + 0x19D8u;
        GUEST_U32(p + 4u) = 4;
        for (uint32_t n = GUEST_U32(head); n != head; n = GUEST_U32(n)) {
            uint32_t q = GUEST_U32(n + 8u);
            if (GUEST_U32(q + 4u) == key && GUEST_U32(q) == 0)
                GUEST_U32(q) = 4;
        }
    }
    g_eax = p;
    guest_return(4);
}

int leaves_writes_mark_by_key_13ac(GuestRange *out, int max)
{
    uint32_t s = g_ecx, key = guest_arg(0), p = list_13ac_find(s, key), head = s + 0x19D8u;
    int n;
    if (!p)
        return 0;
    n = leaves_add_range(out, max, 0, p + 4u, 4);
    for (uint32_t e = GUEST_U32(head); e != head; e = GUEST_U32(e)) {
        uint32_t q = GUEST_U32(e + 8u);
        if (GUEST_U32(q + 4u) == key && GUEST_U32(q) == 0) {
            n = leaves_add_range(out, max, n, q, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
}

/* 0x000FF1C0: the address of 12-byte entry i (argument) at +0x180 of this
 * one's (index +0x00) record in the 0x248-byte table *0x00258544. ret 4. */
void leaves_glue_record_248_entry12(void)
{
    g_edx = GUEST_U32(RECORD_248_TABLE);
    g_ecx = GUEST_U32(g_ecx) * 0x248u + g_edx;
    g_eax = g_ecx + (guest_arg(0) * 3u + 0x60u) * 4u;
    guest_return(4);
}

/* 0x001105C0: obj (argument) +0xDC := the +0x18 of the owner's (+0x00)
 * +0x28 object when bit 2 of the obj's +0x18 object's +0x18 is set, else of
 * its +0x24 object. eax = obj. ret 4. */
void leaves_glue_pick_dc_source(void)
{
    uint32_t obj = guest_arg(0), owner = GUEST_U32(g_ecx);
    g_edx = GUEST_U32(owner + ((*GUEST(uint8_t, GUEST_U32(obj + 0x18u) + 0x18u) & 4u) ? 0x28u : 0x24u));
    g_ecx = GUEST_U32(g_edx + 0x18u);
    GUEST_U32(obj + 0xDCu) = g_ecx;
    g_eax = obj;
    guest_return(4);
}

int leaves_writes_arg0_dc_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0) + 0xDCu, 4); }

/* 0x00128B30: refresh the position +0x2C..+0x34 from the +0x24 object's
 * +0xB0 when there is one. eax = this + 0x2C. */
void leaves_glue_refresh_pos_2c(void)
{
    uint32_t s = g_ecx, src = GUEST_U32(s + 0x24u);
    if (src)
        copy_dwords(s + 0x2Cu, src + 0xB0u, 3);
    g_eax = s + 0x2Cu;
    guest_return(0);
}

int leaves_writes_ecx_2c_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 12); }

/* 0x0010D940: {0x80000000, 0}. eax = this. */
void leaves_glue_init_sentinel_pair(void)
{
    GUEST_U32(g_ecx) = 0x80000000u;
    GUEST_U32(g_ecx + 4u) = 0;
    g_eax = g_ecx;
    guest_return(0);
}

/* ------------------------------------------------------------ batch 27 */

/* 0x00088470: queue an event {id (argument 0), {0, b1, b3, ?} (bytes;
 * arguments 1, 3), value (argument 2), the clock's time} in the 32-entry
 * array of 16-byte records at +0x24 (count +0x20); dropped when full. The
 * fourth byte of the second dword is never set: it is whatever the stack
 * held there (kept: read from the same slot). ret 16. */
void leaves_glue_event_queue_push(void)
{
    uint32_t s = g_ecx, n = GUEST_U32(s + 0x20u);
    uint8_t b1 = *GUEST(uint8_t, g_esp + 8u), b3 = *GUEST(uint8_t, g_esp + 16u);
    uint8_t stale = *GUEST(uint8_t, g_esp - 9u);   /* the local's byte 7 */
    uint32_t t = GUEST_U32(GUEST_U32(CLOCK_HOLDER) + 0x0Cu);
    uint32_t flags = (uint32_t)b1 << 8 | (uint32_t)b3 << 16 | (uint32_t)stale << 24;
    if ((int32_t)n < 32) {
        uint32_t r = (n << 4) + s + 0x24u;
        GUEST_U32(r) = guest_arg(0);
        GUEST_U32(r + 4u) = flags;
        GUEST_U32(r + 8u) = guest_arg(2);
        GUEST_U32(r + 12u) = t;
        GUEST_U32(s + 0x20u) = n + 1u;
        g_edx = t;
        g_eax = r;
    } else {
        g_edx = guest_arg(0);
        g_eax = n;
    }
    guest_return(16);
}

int leaves_writes_event_queue_push(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x20u);
    int k;
    if ((int32_t)n >= 32)
        return 0;
    k = leaves_add_range(out, max, 0, g_ecx + 0x20u, 4);
    return leaves_add_range(out, max, k, (n << 4) + g_ecx + 0x24u, 16);
}

/* Release to a free list, generalised from release_to_free_list
 * (0x001163B0): the same code for other next-pointer offsets. */
static uint32_t live_list_prev_at(uint32_t self, uint32_t obj, uint32_t next_off, int *found)
{
    uint32_t prev = 0;
    *found = 0;
    for (uint32_t p = GUEST_U32(self + 4u); p; prev = p, p = GUEST_U32(p + next_off))
        if (p == obj) {
            *found = 1;
            break;
        }
    return prev;
}

static void release_to_free_list_at(uint32_t next_off)
{
    uint32_t self = g_ecx, obj = guest_arg(0), prev;
    int found;
    if (!obj) {
        guest_return(4);
        return;
    }
    prev = live_list_prev_at(self, obj, next_off, &found);
    if (!found) {
        g_eax = 0;
        g_edx = prev;
        guest_return(4);
        return;
    }
    if (prev)
        GUEST_U32(prev + next_off) = GUEST_U32(obj + next_off);
    else
        GUEST_U32(self + 4u) = GUEST_U32(obj + next_off);
    g_edx = GUEST_U32(self + 8u);
    GUEST_U32(obj + next_off) = g_edx;
    GUEST_U32(self + 8u) = obj;
    GUEST_U32(self + 0x10u) = GUEST_U32(self + 0x10u) + 1u;
    g_eax = obj;
    guest_return(4);
}

static int release_writes_at(GuestRange *out, int max, uint32_t next_off)
{
    uint32_t obj = guest_arg(0), prev;
    int found, n;
    if (!obj)
        return 0;
    prev = live_list_prev_at(g_ecx, obj, next_off, &found);
    if (!found)
        return 0;
    n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    n = leaves_add_range(out, max, n, obj + next_off, 4);
    if (prev)
        n = leaves_add_range(out, max, n, prev + next_off, 4);
    return n;
}

/* 0x001165F0: release_to_free_list with the next pointer at +0x140. */
void leaves_glue_release_to_free_list_140(void) { release_to_free_list_at(0x140u); }
int leaves_writes_release_140(GuestRange *out, int max) { return release_writes_at(out, max, 0x140u); }

/* 0x00116710: release_to_free_list with the next pointer at +0x08. */
void leaves_glue_release_to_free_list_08(void) { release_to_free_list_at(0x08u); }
int leaves_writes_release_08(GuestRange *out, int max) { return release_writes_at(out, max, 0x08u); }

/* 0x00116530: release_to_free_list with the next pointer at +0x44. */
void leaves_glue_release_to_free_list_44(void) { release_to_free_list_at(0x44u); }
int leaves_writes_release_44(GuestRange *out, int max) { return release_writes_at(out, max, 0x44u); }

/* 0x0008DC70 */
void leaves_glue_is_ee6c29ec_or_55546bf7(void)
{
    static const uint32_t ids[] = { 0xEE6C29ECu, 0x55546BF7u };
    glue_id_in_set(ids, 2);
}

/* 0x000D1D80: set the floats +0x8DC + 4i to v (argument 1) for each bit i
 * of the byte mask (argument 0); the loop runs over 16 bits but a byte
 * reaches only the first 8. eax = 16. ret 8. */
void leaves_glue_set_masked_floats(void)
{
    uint32_t s = g_ecx, mask = *GUEST(uint8_t, g_esp + 4u), v = GUEST_U32(g_esp + 8u);
    for (uint32_t i = 0; i < 8; i++)
        if (mask & (1u << i))
            GUEST_U32(s + 0x8DCu + 4u * i) = v;
    g_ecx = 15;
    g_edx = s + 0x8DCu + 64u;
    g_eax = 16;
    guest_return(8);
}

int leaves_writes_ecx_8dc_32(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x8DCu, 32); }

/* 0x001024F0: rewind: +0x00 := 1, words +0x04/+0x06 and +0x08 := 0, +0x0C
 * := +0x10, +0x20 := +0x24. eax = +0x10. */
void leaves_glue_rewind_1024f0(void)
{
    uint32_t s = g_ecx;
    g_edx = GUEST_U32(s + 0x24u);
    GUEST_U32(s + 8u) = 0;
    *GUEST(uint16_t, s + 4u) = 0;
    *GUEST(uint16_t, s + 6u) = 0;
    g_eax = GUEST_U32(s + 0x10u);
    GUEST_U32(s) = 1;
    GUEST_U32(s + 0x0Cu) = g_eax;
    GUEST_U32(s + 0x20u) = g_edx;
    guest_return(0);
}

int leaves_writes_ecx_24(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x24); }

/* 0x000605F0: constructor from seven arguments: four 8-byte values
 * (*arguments 0..3) at +0x00..+0x1F, two 12-byte values (*arguments 4, 5)
 * at +0x20 and +0x2C, argument 6 at +0x38. eax = this. ret 28. */
void leaves_glue_construct_from7(void)
{
    uint32_t d = g_ecx;
    for (uint32_t i = 0; i < 4; i++)
        copy_dwords(d + 8u * i, guest_arg(i), 2);
    copy_dwords(d + 0x20u, guest_arg(4), 3);
    copy_dwords(d + 0x2Cu, guest_arg(5), 3);
    g_edx = guest_arg(6);
    GUEST_U32(d + 0x38u) = g_edx;
    g_ecx = GUEST_U32(guest_arg(5) + 8u);
    g_eax = d;
    guest_return(28);
}

/* 0x000FA2F0: by the message id (argument's +0x00): 0x55B18329 clears and
 * 0x2769C38A sets bit 5 of the +0x2C of the message's +0x1C object. eax =
 * that object, or the id when nothing matched. ret 4. */
void leaves_glue_msg_flag_20(void)
{
    uint32_t m = guest_arg(0), id = GUEST_U32(m);
    g_ecx = m;
    g_eax = id;
    if (id == 0x55B18329u) {
        g_eax = GUEST_U32(m + 0x1Cu);
        GUEST_U32(g_eax + 0x2Cu) &= ~0x20u;
    } else if (id == 0x2769C38Au) {
        g_eax = GUEST_U32(m + 0x1Cu);
        GUEST_U32(g_eax + 0x2Cu) |= 0x20u;
    }
    guest_return(4);
}

int leaves_writes_msg_flag_20(GuestRange *out, int max)
{
    uint32_t m = guest_arg(0), id = GUEST_U32(m);
    if (id != 0x55B18329u && id != 0x2769C38Au)
        return 0;
    return leaves_add_range(out, max, 0, GUEST_U32(m + 0x1Cu) + 0x2Cu, 4);
}

/* ------------------------------------------------------------ batch 28 */

/* 0x00118000: *out (argument 0) := the node of this circular list (the
 * list is its own sentinel; payload at +0x08) holding the value (argument
 * 1), or the sentinel. eax = out. ret 8. */
void leaves_glue_list_find_node(void)
{
    uint32_t head = g_ecx, v = guest_arg(1), n;
    for (n = GUEST_U32(head); n != head; n = GUEST_U32(n))
        if (GUEST_U32(n + 8u) == v)
            break;
    GUEST_U32(guest_arg(0)) = n;
    g_edx = n;
    g_eax = guest_arg(0);
    guest_return(8);
}

int leaves_writes_arg0_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 4); }

/* 0x0012C060: default constructor, base vtable 0x002370A8 then 0x002377C8:
 * +0x04, +0x0C, +0x20, +0x48 := 0, +0x08 := 8, byte +0x10 := 0, word
 * +0x24 := 10, +0x28 := 0.0; +0x14..+0x1C and +0x2C..+0x34 := the vector
 * at 0x00278BEC, +0x38..+0x44 := the four floats at 0x002509CC. eax =
 * this. */
void leaves_glue_construct_2377c8(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0x002370A8u;
    GUEST_U32(d + 8u) = 8;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    *GUEST(uint8_t, d + 0x10u) = 0;
    copy_dwords(d + 0x14u, 0x00278BECu, 3);
    GUEST_U32(d) = 0x002377C8u;
    GUEST_U32(d + 0x20u) = 0;
    *GUEST(uint16_t, d + 0x24u) = 10;
    GUEST_U32(d + 0x28u) = 0;
    copy_dwords(d + 0x2Cu, 0x00278BECu, 3);
    copy_dwords(d + 0x38u, 0x002509CCu, 4);
    GUEST_U32(d + 0x48u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_ecx_4c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x4C); }

/* 0x00018FB0: set or clear bit n (argument 0, mod 32) of +0xD0 by the byte
 * argument 1. eax = this. ret 8. */
void leaves_glue_set_bit_d0(void)
{
    uint32_t s = g_ecx, n = guest_arg(0), m = 1u << (n & 31u);
    g_eax = s;
    if (*GUEST(uint8_t, g_esp + 8u)) {
        GUEST_U32(s + 0xD0u) |= m;
        g_ecx = n;
        g_edx = m;
    } else {
        g_ecx = GUEST_U32(s + 0xD0u) & ~m;
        GUEST_U32(s + 0xD0u) = g_ecx;
        g_edx = ~m;
    }
    guest_return(8);
}

int leaves_writes_ecx_d0_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xD0u, 4); }

/* 0x0006B730: recognise the id at +0x00 and fill in its handling: some ids
 * set the byte flag +0x04 (one of them also +0x08 := 0x0022B508), two
 * store a handler address in +0x04 (dword), one only answers yes. al = 1
 * when recognised, else 0 (over the id's upper bytes). */
void leaves_glue_recognise_id_6b730(void)
{
    uint32_t s = g_ecx, id = GUEST_U32(s);
    uint8_t r = 1;
    switch (id) {
    case 0x9856C1D2u: case 0x17539B2Au: case 0x984D8FD9u:
        *GUEST(uint8_t, s + 4u) = 1;
        break;
    case 0x3146F268u:
        *GUEST(uint8_t, s + 4u) = 1;
        GUEST_U32(s + 8u) = 0x0022B508u;
        break;
    case 0xD35A7FDCu:
        break;
    case 0xE6696813u:
        GUEST_U32(s + 4u) = 0x00119500u;
        break;
    case 0xF41C19CDu:
        GUEST_U32(s + 4u) = 0x0022B4FCu;
        break;
    default:
        r = 0;
    }
    g_eax = (id & ~0xFFu) | r;
    guest_return(0);
}

int leaves_writes_ecx_4_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 4u, 8); }

/* 0x00043370 */
void leaves_glue_is_one_of_three_ids_b(void)
{
    static const uint32_t ids[] = { 0xAB958B2Cu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 3);
}

/* 0x00067450: initialise: +0x00..+0x1C := 0, +0x20 := 0.1, +0x24 := 0.5,
 * +0x2C, +0x30 := 0 (+0x28 untouched). eax = this. */
void leaves_glue_init_67450(void)
{
    uint32_t d = g_ecx;
    for (uint32_t off = 0; off < 0x20u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x20u) = 0x3DCCCCCDu;
    GUEST_U32(d + 0x24u) = 0x3F000000u;
    GUEST_U32(d + 0x2Cu) = 0;
    GUEST_U32(d + 0x30u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

int leaves_writes_ecx_34(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x34); }

/* 0x0010DB90: the end of the fixed part of a vertex, +0x04 + the sizes
 * the format flags (+0x00) imply (bit 0: 4, bit 1: 16, bit 2: 4, bit 3: 16,
 * bit 4: 20); 0 unless bit 5 is set. */
void leaves_glue_vertex_part_end(void)
{
    uint32_t f = GUEST_U32(g_ecx), sz = 0;
    if (!(f & 0x20u)) {
        g_eax = 0;
        guest_return(0);
        return;
    }
    if (f & 1u) sz = 4;
    if (f & 2u) sz += 0x10u;
    if (f & 4u) sz += 4u;
    if (f & 8u) sz += 0x10u;
    if (f & 0x10u) sz += 0x14u;
    g_edx = sz;
    g_eax = GUEST_U32(g_ecx + 4u) + sz;
    guest_return(0);
}

/* 0x00131540: +0x5C := v (argument), mirrored into the +0x0C of the +0x24
 * object's +0x0C object when there is one (eax = that object then, else
 * untouched). ret 4. */
void leaves_glue_set_5c_mirror(void)
{
    uint32_t s = g_ecx, v = GUEST_U32(g_esp + 4u), p;
    GUEST_U32(s + 0x5Cu) = v;
    p = GUEST_U32(s + 0x24u);
    g_ecx = p;
    if (p) {
        g_eax = GUEST_U32(p + 0x0Cu);
        GUEST_U32(g_eax + 0x0Cu) = v;
    }
    guest_return(4);
}

int leaves_writes_set_5c_mirror(GuestRange *out, int max)
{
    uint32_t p = GUEST_U32(g_ecx + 0x24u);
    int n = leaves_add_range(out, max, 0, g_ecx + 0x5Cu, 4);
    if (p)
        n = leaves_add_range(out, max, n, GUEST_U32(p + 0x0Cu) + 0x0Cu, 4);
    return n;
}

/* 0x0018CB80: initialise: +0x00..+0x1C, +0x24, +0x30, +0x38..+0x48 := 0;
 * +0x20, +0x34, +0x50 := 1.0; +0x4C := 0.05; +0x54 := 4; byte +0x58 := 0
 * (+0x28, +0x2C untouched). eax = this. */
void leaves_glue_init_18cb80(void)
{
    uint32_t d = g_ecx;
    for (uint32_t off = 0; off < 0x20u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x20u) = 0x3F800000u;
    GUEST_U32(d + 0x24u) = 0;
    GUEST_U32(d + 0x30u) = 0;
    GUEST_U32(d + 0x34u) = 0x3F800000u;
    for (uint32_t off = 0x38; off <= 0x48u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x4Cu) = 0x3D4CCCCDu;
    GUEST_U32(d + 0x50u) = 0x3F800000u;
    GUEST_U32(d + 0x54u) = 4;
    *GUEST(uint8_t, d + 0x58u) = 0;
    g_eax = d;
    g_ecx = 0;
    g_edx = 0x3F800000u;
    guest_return(0);
}

int leaves_writes_ecx_59(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x59); }

/* ------------------------------------------------------------ batch 29 */

/* 0x0001A790: constructor from four arguments (+0x00..+0x0C); the rest up
 * to +0x40 zero (bytes +0x14..+0x16 and +0x3C, dwords elsewhere; +0x17 and
 * +0x3D..+0x3F untouched). eax = this. ret 16. */
void leaves_glue_construct_from4(void)
{
    uint32_t d = g_ecx;
    for (uint32_t i = 0; i < 4; i++)
        GUEST_U32(d + 4u * i) = guest_arg(i);
    GUEST_U32(d + 0x10u) = 0;
    *GUEST(uint8_t, d + 0x14u) = 0;
    *GUEST(uint8_t, d + 0x15u) = 0;
    *GUEST(uint8_t, d + 0x16u) = 0;
    for (uint32_t off = 0x18; off <= 0x38u; off += 4u)
        GUEST_U32(d + off) = 0;
    *GUEST(uint8_t, d + 0x3Cu) = 0;
    GUEST_U32(d + 0x40u) = 0;
    g_edx = guest_arg(3);
    g_ecx = 0;
    g_eax = d;
    guest_return(16);
}

int leaves_writes_ecx_44(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x44); }

/* 0x0006AD10: append a value (argument 1) to this list (the list is its own
 * sentinel {next, prev}; size +0x0C) in a node {next, prev, value} taken
 * from the free list (+0x20; nodes-in-use +0x24). *out (argument 0) := the
 * node. eax = out. ret 8. */
void leaves_glue_list_push_pooled(void)
{
    uint32_t l = g_ecx, tail = GUEST_U32(l + 4u), node;
    GUEST_U32(l + 0x0Cu) = GUEST_U32(l + 0x0Cu) + 1u;
    node = GUEST_U32(l + 0x20u);
    GUEST_U32(l + 0x20u) = GUEST_U32(node);
    GUEST_U32(node + 4u) = tail;
    GUEST_U32(node + 8u) = guest_arg(1);
    GUEST_U32(node) = l;
    GUEST_U32(l + 4u) = node;
    GUEST_U32(tail) = node;
    GUEST_U32(l + 0x24u) = GUEST_U32(l + 0x24u) + 1u;
    GUEST_U32(guest_arg(0)) = node;
    g_edx = node;
    g_eax = guest_arg(0);
    guest_return(8);
}

int leaves_writes_list_push_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx;
    int n = leaves_add_range(out, max, 0, l + 4u, 0x24);
    n = leaves_add_range(out, max, n, GUEST_U32(l + 0x20u), 12);
    n = leaves_add_range(out, max, n, GUEST_U32(l + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x0010DBD0: vertex_part_end (0x0010DB90) one part further: gated on bit
 * 6, and bit 5 adds 20 more. */
void leaves_glue_vertex_part_end2(void)
{
    uint32_t f = GUEST_U32(g_ecx), sz = 0;
    if (!(f & 0x40u)) {
        g_eax = 0;
        guest_return(0);
        return;
    }
    if (f & 1u) sz = 4;
    if (f & 2u) sz += 0x10u;
    if (f & 4u) sz += 4u;
    if (f & 8u) sz += 0x10u;
    if (f & 0x10u) sz += 0x14u;
    if (f & 0x20u) sz += 0x14u;
    g_edx = sz;
    g_eax = GUEST_U32(g_ecx + 4u) + sz;
    guest_return(0);
}

/* 0x00112E90: +0x14 := the argument (stored only when different). eax =
 * it. ret 4. */
void leaves_glue_set_14_if_changed(void)
{
    g_eax = guest_arg(0);
    if (GUEST_U32(g_ecx + 0x14u) != g_eax)
        GUEST_U32(g_ecx + 0x14u) = g_eax;
    guest_return(4);
}

/* 0x0004C060: *0x0025FCEC -> +0x38 -> +0x30 -> +0x134, or 0 when either of
 * the first two links is null. */
void leaves_glue_global_25fcec_chain(void)
{
    uint32_t p = GUEST_U32(0x0025FCECu);
    if (p && (p = GUEST_U32(p + 0x38u)) != 0)
        g_eax = GUEST_U32(GUEST_U32(p + 0x30u) + 0x134u);
    else
        g_eax = 0;
    guest_return(0);
}

/* 0x000C0B00: copy +0x30..+0xBF into the same place of the argument. eax =
 * it. ret 4. */
void leaves_glue_copy_30_c0(void)
{
    uint32_t d = guest_arg(0);
    copy_dwords(d + 0x30u, g_ecx + 0x30u, 0x24);
    g_eax = d;
    guest_return(4);
}

int leaves_writes_arg0_30_90(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0) + 0x30u, 0x90); }

/* 0x000C6AE0: constructor, vtable 0x002320D8, reference count 1, +0x08 :=
 * the argument. eax = this. ret 4. */
void leaves_glue_construct_2320d8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d) = 0x002320D8u;
    GUEST_U32(d + 8u) = g_ecx;
    g_eax = d;
    guest_return(4);
}

/* 0x000D0960: claim a free slot (its +0x04 is 0) of the eight 20-byte slots
 * at 0x002789B0 and write its handle to *ecx: (generation & 0xFFFF |
 * 0x10000) << 3 | index -- the form slot_2789b0_from_handle (0x000D09B0)
 * checks -- the generation counter at 0x0024B8A0 going up. Returns the slot,
 * or 0 when all are taken. */
static int32_t slot_2789b0_free(void)
{
    for (int32_t i = 0; i < 8; i++)
        if (GUEST_U32(0x002789B4u + 20u * (uint32_t)i) == 0)
            return i;
    return -1;
}

void leaves_glue_slot_2789b0_claim(void)
{
    int32_t i = slot_2789b0_free();
    if (i < 0) {
        g_edx = 8;
        g_eax = 0;
        guest_return(0);
        return;
    }
    {
        uint32_t g = GUEST_U32(0x0024B8A0u);
        GUEST_U32(0x0024B8A0u) = g + 1u;
        GUEST_U32(g_ecx) = (((g & 0xFFFFu) | 0x10000u) << 3) | (uint32_t)i;
        g_edx = (uint32_t)i;
        g_eax = 0x002789B0u + 20u * (uint32_t)i;
    }
    guest_return(0);
}

int leaves_writes_slot_2789b0_claim(GuestRange *out, int max)
{
    int n;
    if (slot_2789b0_free() < 0)
        return 0;
    n = leaves_add_range(out, max, 0, g_ecx, 4);
    return leaves_add_range(out, max, n, 0x0024B8A0u, 4);
}

/* 0x000D7F40: set up a cubic segment from p0, p1, p2, p3 and a duration
 * (five float arguments), SSE single, with k = the constant at 0x00226190
 * and k2 at 0x002289F8: c0 = ((k p1 - p0) - k p2) + p3, c1 = (k p0 - k2
 * p1) + k p2, c2 = k p1 - k p0, c3 = p0; +0x10 := 1 / duration, +0x14 :=
 * duration. eax untouched. ret 20. */
void leaves_glue_cubic_segment_setup(void)
{
    uint32_t s = g_ecx;
    float p0 = *GUEST(float, g_esp + 4u), p1 = *GUEST(float, g_esp + 8u);
    float p2 = *GUEST(float, g_esp + 12u), p3 = *GUEST(float, g_esp + 16u);
    float dur = *GUEST(float, g_esp + 20u);
    float k = *GUEST(float, 0x00226190u), k2 = *GUEST(float, 0x002289F8u);
    float kp1 = p1 * k, k2p1 = p1 * k2, kp2 = p2 * k, kp0 = p0 * k;
    *GUEST(float, s + 0x14u) = dur;
    *GUEST(float, s + 0x10u) = CONST_225C28_F / dur;
    *GUEST(float, s) = ((kp1 - p0) - kp2) + p3;
    *GUEST(float, s + 4u) = (kp0 - k2p1) + kp2;
    *GUEST(float, s + 8u) = kp1 - kp0;
    *GUEST(float, s + 0x0Cu) = p0;
    guest_return(20);
}

int leaves_writes_ecx_18b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x18); }

/* ------------------------------------------------------------ batch 30 */

/* 0x0011C080: start (or restart) a timed state with duration t (argument).
 * When t > 0 (the constant at 0x00225C20): +0x1C := +0x18, state +0x10 :=
 * 1, +0x20 := t, byte +0x24 := 0 (eax = t's bits). Then an idle state (0)
 * becomes 2 with +0x18 := 0; any other sets byte +0x24 := 1. Otherwise eax
 * is the fnstsw of the test. ret 4. */
void leaves_glue_timed_state_start(void)
{
    uint32_t s = g_ecx;
    uint16_t cc = x87_compare(*GUEST(float, g_esp + 4u), CONST_225C20_F);
    g_eax = (g_eax & 0xFFFF0000u) | x87_status_word();
    g_edx = 0;
    if (!(cc & (X87_C0 | X87_C3))) {
        GUEST_U32(s + 0x1Cu) = GUEST_U32(s + 0x18u);
        g_eax = GUEST_U32(g_esp + 4u);
        GUEST_U32(s + 0x10u) = 1;
        GUEST_U32(s + 0x20u) = g_eax;
        *GUEST(uint8_t, s + 0x24u) = 0;
    }
    if (GUEST_U32(s + 0x10u) == 0) {
        GUEST_U32(s + 0x10u) = 2;
        GUEST_U32(s + 0x18u) = 0;
    } else {
        *GUEST(uint8_t, s + 0x24u) = 1;
    }
    guest_return(4);
}

int leaves_writes_ecx_10_15(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 0x15); }

/* 0x0012C120 */
void leaves_glue_is_b56127fa_or_ffee9e41(void)
{
    static const uint32_t ids[] = { 0xB56127FAu, 0xFFEE9E41u };
    glue_id_in_set(ids, 2);
}

/* 0x00133220: refresh +0x34..+0x43 from the +0x30 of the +0x20 object's
 * +0x3C object, when there is a +0x20 object. eax = this + 0x34. */
void leaves_glue_refresh_34(void)
{
    uint32_t s = g_ecx, p = GUEST_U32(s + 0x20u);
    if (p)
        copy_dwords(s + 0x34u, GUEST_U32(p + 0x3Cu) + 0x30u, 4);
    g_eax = s + 0x34u;
    guest_return(0);
}

int leaves_writes_ecx_34_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x34u, 16); }

/* 0x00181050: constructor, vtable 0x0023D758, +0x08 := the argument, whose
 * reference count (word +0x06) goes up. eax = this. ret 4. */
void leaves_glue_construct_23d758(void)
{
    uint32_t d = g_ecx, a = guest_arg(0);
    GUEST_U32(d) = 0x0023D758u;
    GUEST_U32(d + 8u) = a;
    *GUEST(uint16_t, a + 6u) = (uint16_t)(*GUEST(uint16_t, a + 6u) + 1u);
    g_ecx = a;
    g_eax = d;
    guest_return(4);
}

int leaves_writes_construct_23d758(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 12);
    return leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* 0x0010DAC0: the vertex size the format flags (+0x00) imply: bit 0: 4,
 * bit 1: 16, bit 2: 4, bit 3: 16, bits 4..7: 20 each, bits 8, 9: 4 each. */
void leaves_glue_vertex_size(void)
{
    static const uint8_t sizes[10] = { 4, 16, 4, 16, 20, 20, 20, 20, 4, 4 };
    uint32_t f = GUEST_U32(g_ecx), sz = 0;
    for (int i = 0; i < 10; i++)
        if (f & (1u << i))
            sz += sizes[i];
    g_ecx = f;
    g_eax = sz;
    guest_return(0);
}

/* 0x00122720: 1 when bit 0 of the byte at 0x002867F4 is clear. */
void leaves_glue_flag_2867f4_clear(void)
{
    g_eax = ~(uint32_t)*GUEST(uint8_t, 0x002867F4u) & 1u;
    guest_return(0);
}

/* 0x00139960: attach a child (argument) at +0x244 and give it a callback:
 * child +0x60 := 0x001398F0, +0x64 := this. eax = the child. ret 4. */
void leaves_glue_attach_child_244(void)
{
    uint32_t c = guest_arg(0);
    GUEST_U32(g_ecx + 0x244u) = c;
    GUEST_U32(c + 0x60u) = 0x001398F0u;
    GUEST_U32(c + 0x64u) = g_ecx;
    g_eax = c;
    guest_return(4);
}

int leaves_writes_attach_child_244(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x244u, 4);
    return leaves_add_range(out, max, n, guest_arg(0) + 0x60u, 8);
}

/* 0x00042B70: the sum of the float +0x14 over the n 0xA8-byte records at
 * +0x2C, n = the dword the +0x24 object's +0x7C points at; x87, in record
 * order (the original unrolls by four), starting from 0.0 (0x00225C20).
 * ST0. */
void leaves_glue_sum_records_a8(void)
{
    uint32_t s = g_ecx;
    int32_t n = (int32_t)GUEST_U32(GUEST_U32(GUEST_U32(s + 0x24u) + 0x7Cu));
    uint32_t base = GUEST_U32(s + 0x2Cu);
    double sum = CONST_225C20_F;
    for (int32_t i = 0; i < n; i++)
        sum = x87_round(sum + *GUEST(float, base + (uint32_t)i * 0xA8u + 0x14u));
    guest_return(0);
    guest_return_st0(sum);
}

/* 0x000889F0 */
void leaves_glue_is_one_of_five_ids_c(void)
{
    static const uint32_t ids[] = { 0xCDEF6718u, 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}

/* ------------------------------------------------------------ batch 31 */

/* 0x00097B30: attach a source (argument 0) at +0x2C with its +0xBC block
 * at +0x30 (0 without a source), and byte +0x36 := argument 1. ret 8. */
void leaves_glue_attach_source_2c(void)
{
    uint32_t s = g_ecx, p = guest_arg(0);
    uint8_t b = *GUEST(uint8_t, g_esp + 8u);
    GUEST_U32(s + 0x2Cu) = p;
    if (p) {
        GUEST_U32(s + 0x30u) = p + 0xBCu;
        g_eax = ((p + 0xBCu) & ~0xFFu) | b;
    } else {
        GUEST_U32(s + 0x30u) = 0;
        g_edx = (g_edx & ~0xFFu) | b;
        g_eax = 0;
    }
    *GUEST(uint8_t, s + 0x36u) = b;
    guest_return(8);
}

int leaves_writes_ecx_2c_11(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 11); }

/* 0x000CE870: how many of the entries of table i (argument; tables at
 * +0x3404) are in use: a table is {count - 1, then 8-byte entries whose
 * first dword is non-zero when used}. ret 4. */
void leaves_glue_count_used_3404(void)
{
    uint32_t t = GUEST_U32(g_ecx + guest_arg(0) * 4u + 0x3404u), r = 0;
    g_edx = t;
    if (t) {
        int32_t n = (int32_t)(GUEST_U32(t) + 1u);
        for (int32_t k = 0; k < n; k++)
            if (GUEST_U32(t + 4u + 8u * (uint32_t)k))
                r++;
    }
    g_eax = r;
    guest_return(4);
}

/* 0x000E0BB0: project x (argument 0) through two linear maps a = +0x38 x +
 * +0x48, b = +0x3C x + +0x4C: out (argument 1) := {a / b computed as
 * (1/b) * a, 1/b}. SSE single. eax = out. ret 8. */
void leaves_glue_project_linear(void)
{
    uint32_t s = g_ecx, out = guest_arg(1);
    float x = *GUEST(float, g_esp + 4u);
    float a = *GUEST(float, s + 0x38u) * x + *GUEST(float, s + 0x48u);
    float b = *GUEST(float, s + 0x3Cu) * x + *GUEST(float, s + 0x4Cu);
    float inv = CONST_225C28_F / b;
    *GUEST(float, out + 4u) = inv;
    *GUEST(float, out) = inv * a;
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg1_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 8); }

/* 0x000FD7A0: drop the last node of this list (prev pointer +0x04; size
 * +0x0C): unlink, clear its link, push it on the free list (+0x20) and
 * count nodes-in-use (+0x24) down. eax = the node. */
void leaves_glue_list_drop_last(void)
{
    uint32_t l = g_ecx, node = GUEST_U32(l + 4u);
    uint32_t next = GUEST_U32(node), prev = GUEST_U32(node + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(node) = 0;
    GUEST_U32(node + 4u) = 0;
    GUEST_U32(l + 0x0Cu) = GUEST_U32(l + 0x0Cu) - 1u;
    g_edx = GUEST_U32(l + 0x20u);
    GUEST_U32(node) = g_edx;
    GUEST_U32(l + 0x20u) = node;
    GUEST_U32(l + 0x24u) = GUEST_U32(l + 0x24u) - 1u;
    g_eax = node;
    guest_return(0);
}

int leaves_writes_list_drop_last(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = GUEST_U32(l + 4u);
    int n = leaves_add_range(out, max, 0, node, 8);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, l + 0x0Cu, 4);
    return leaves_add_range(out, max, n, l + 0x20u, 8);
}

/* 0x000FF3C0: set the byte flag +0x04 (argument). Turning it off zeroes the
 * floats +0x1F8 and +0x1FC of this one's (index +0x00) 0x248-byte record in
 * *0x00258544 and marks the record (byte +0x246 := 1). eax: the table base
 * on that path, otherwise untouched. ret 4. */
void leaves_glue_set_flag_4_record(void)
{
    uint32_t s = g_ecx;
    uint8_t on = *GUEST(uint8_t, g_esp + 4u);
    if (!on) {
        uint32_t t = GUEST_U32(RECORD_248_TABLE);
        if (*GUEST(uint8_t, s + 4u)) {
            uint32_t r = GUEST_U32(s) * 0x248u + t;
            GUEST_U32(r + 0x1F8u) = 0;
            GUEST_U32(r + 0x1FCu) = 0;
            *GUEST(uint8_t, r + 0x246u) = 1;
        }
        g_eax = t;
    }
    *GUEST(uint8_t, s + 4u) = on;
    guest_return(4);
}

int leaves_writes_set_flag_4_record(GuestRange *out, int max)
{
    uint32_t s = g_ecx, r;
    int n = leaves_add_range(out, max, 0, s + 4u, 1);
    if (*GUEST(uint8_t, g_esp + 4u) || !*GUEST(uint8_t, s + 4u))
        return n;
    r = GUEST_U32(s) * 0x248u + GUEST_U32(RECORD_248_TABLE);
    n = leaves_add_range(out, max, n, r + 0x1F8u, 8);
    return leaves_add_range(out, max, n, r + 0x246u, 1);
}

/* 0x001046D0: the +0xA0 of the object at +0x00, or 0 without one. */
void leaves_glue_field_0_a0(void)
{
    uint32_t p = GUEST_U32(g_ecx);
    g_eax = p ? GUEST_U32(p + 0xA0u) : 0u;
    guest_return(0);
}

/* 0x0003C350: default constructor, vtable 0x00228B88, an empty list at
 * +0x04 {self, self, 0, 0, 0}. eax = this. */
void leaves_glue_construct_228b88(void)
{
    uint32_t d = g_ecx, l = d + 4u;
    GUEST_U32(d) = 0x00228B88u;
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    GUEST_U32(l + 12u) = 0;
    GUEST_U32(l + 16u) = 0;
    g_eax = d;
    g_ecx = 0;
    g_edx = l;
    guest_return(0);
}

/* 0x0005AC90: initialise: +0x00 := 0, then six {6, 5.0} pairs at +0x04.
 * eax = this. */
void leaves_glue_init_six_pairs(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0;
    for (uint32_t k = 0; k < 6; k++) {
        GUEST_U32(d + 4u + 8u * k) = 6;
        GUEST_U32(d + 8u + 8u * k) = 0x40A00000u;
    }
    g_eax = d;
    g_ecx = 0x40A00000u;
    g_edx = d + 0x2Cu;
    guest_return(0);
}

/* 0x00088430: constructor: +0x00 := the argument, +0x04..+0x14 and +0x20
 * := 0, and the first dword of each of 32 16-byte slots at +0x24 := 0.
 * eax = this. ret 4. */
void leaves_glue_construct_slots32(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = guest_arg(0);
    for (uint32_t off = 4; off <= 0x14u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x20u) = 0;
    for (uint32_t k = 0; k < 32; k++)
        GUEST_U32(d + 0x24u + 16u * k) = 0;
    g_eax = d;
    g_ecx = d + 0x24u + 0x200u;
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_218(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x218); }

/* ------------------------------------------------------------ batch 32 */

/* 0x000A9E60: default constructor, vtable 0x002302D0: +0x04 := -1,
 * +0x08/+0x0C := 0x1FE, words +0x28/+0x2A := 1, +0x24 and +0x2C..+0x34 :=
 * 1.0, +0x38 := 0. eax = this. */
void leaves_glue_construct_2302d0(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 8u) = 0x1FEu;
    GUEST_U32(d + 0x0Cu) = 0x1FEu;
    GUEST_U32(d + 4u) = 0xFFFFFFFFu;
    GUEST_U32(d + 0x24u) = 0x3F800000u;
    *GUEST(uint16_t, d + 0x28u) = 1;
    *GUEST(uint16_t, d + 0x2Au) = 1;
    GUEST_U32(d + 0x2Cu) = 0x3F800000u;
    GUEST_U32(d + 0x30u) = 0x3F800000u;
    GUEST_U32(d + 0x34u) = 0x3F800000u;
    GUEST_U32(d + 0x38u) = 0;
    GUEST_U32(d) = 0x002302D0u;
    g_eax = d;
    g_ecx = 0x3F800000u;
    g_edx = 1;
    guest_return(0);
}

int leaves_writes_ecx_3c_b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3C); }

/* 0x000B73D0: constructor from a descriptor (argument), vtables 0x00230CB4,
 * 0x00230E50, 0x00230E90 in turn, reference count 1: +0x08/+0x0C := desc
 * +0x00/+0x04, +0x10..+0x1F := desc +0x10..+0x1F; then +0x1C := the
 * smallest of +0x10, +0x14, +0x18 by x87 compares (the second of a pair
 * when unordered), stored through the x87. eax = this. ret 4. */
void leaves_glue_construct_230e90(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    float a, b, c, m;
    GUEST_U32(d) = 0x00230CB4u;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d) = 0x00230E50u;
    GUEST_U32(d + 8u) = GUEST_U32(s);
    GUEST_U32(d + 0x0Cu) = GUEST_U32(s + 4u);
    GUEST_U32(d) = 0x00230E90u;
    copy_dwords(d + 0x10u, s + 0x10u, 4);
    a = *GUEST(float, d + 0x10u);
    b = *GUEST(float, d + 0x14u);
    c = *GUEST(float, d + 0x18u);
    m = ((x87_compare(a, b) & (X87_C0 | X87_C2)) == X87_C0) ? a : b;
    *GUEST(float, d + 0x1Cu) = x87_float_copy(m);
    if (!(x87_compare(m, c) & (X87_C0 | X87_C3)))
        m = c;
    *GUEST(float, d + 0x1Cu) = x87_float_copy(m);
    g_eax = d;
    guest_return(4);
}

int leaves_writes_ecx_20b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x20); }

/* 0x000B8CE0: +0x08, +0x0C := the two arguments. eax = the first.
 * ret 8. */
void leaves_glue_set_8_c(void)
{
    g_eax = guest_arg(0);
    g_edx = guest_arg(1);
    GUEST_U32(g_ecx + 8u) = g_eax;
    GUEST_U32(g_ecx + 0x0Cu) = g_edx;
    guest_return(8);
}

/* 0x000C6480: constructor, vtable 0x002320C8, reference count 1, +0x08 :=
 * the argument (construct_2320d8, 0x000C6AE0, with another vtable). eax =
 * this. ret 4. */
void leaves_glue_construct_2320c8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d) = 0x002320C8u;
    GUEST_U32(d + 8u) = g_ecx;
    g_eax = d;
    guest_return(4);
}

/* 0x000D1DC0: retarget channel values (see set_masked_floats, 0x000D1D80):
 * for each bit i of the byte mask (argument 0): when the time t (argument
 * 2) exceeds the epsilon at 0x0023332C the rate +0x99C + 4i := (v -
 * current +0x91C + 4i) * (1 / t), else the current := v (argument 1);
 * either way the target +0x95C + 4i := v. SSE single. eax = 16. ret 12. */
void leaves_glue_retarget_masked(void)
{
    uint32_t s = g_ecx, mask = *GUEST(uint8_t, g_esp + 4u);
    float v = *GUEST(float, g_esp + 8u), t = *GUEST(float, g_esp + 12u);
    float inv = CONST_225C28_F / t, eps = *GUEST(float, 0x0023332Cu);
    for (uint32_t i = 0; i < 8; i++) {
        uint32_t cur = s + 0x91Cu + 4u * i;
        if (!(mask & (1u << i)))
            continue;
        if (t > eps)
            *GUEST(float, cur + 0x80u) = (v - *GUEST(float, cur)) * inv;
        else
            *GUEST(float, cur) = v;
        *GUEST(float, cur + 0x40u) = v;
    }
    g_ecx = 15;
    g_edx = s + 0x91Cu + 64u;
    g_eax = 16;
    guest_return(12);
}

int leaves_writes_ecx_91c_a0(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x91Cu, 0xA0); }

/* 0x000D9C00: entry ecx (1..9) of the dword table at 0x00250B28; any other
 * index gives entry 1. */
void leaves_glue_table_250b28_at(void)
{
    uint32_t i = g_ecx;
    g_eax = GUEST_U32(i >= 1u && i <= 9u ? 0x00250B28u + 4u * i : 0x00250B2Cu);
    guest_return(0);
}

/* 0x000DABA0: exchange +0x18 with the argument: returns the old value.
 * ret 4. */
void leaves_glue_exchange_18(void)
{
    g_edx = guest_arg(0);
    g_eax = GUEST_U32(g_ecx + 0x18u);
    GUEST_U32(g_ecx + 0x18u) = g_edx;
    guest_return(4);
}

int leaves_writes_ecx_18_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x18u, 4); }

/* 0x0010BC50: dst (ecx) := the 3x4 matrix at src (edx; rows 16 bytes
 * apart, translation in the fourth column) as a 4x4 with the translation
 * moved to the bottom row: rows {r0, 0}, {r1, 0}, {r2, 0}, {t, 1.0}. */
void leaves_glue_mat34_to_mat44(void)
{
    uint32_t d = g_ecx, s = g_edx;
    for (uint32_t r = 0; r < 3; r++) {
        copy_dwords(d + 16u * r, s + 16u * r, 3);
        GUEST_U32(d + 16u * r + 12u) = 0;
    }
    GUEST_U32(d + 0x30u) = GUEST_U32(s + 0x0Cu);
    GUEST_U32(d + 0x34u) = GUEST_U32(s + 0x1Cu);
    GUEST_U32(d + 0x38u) = GUEST_U32(s + 0x2Cu);
    GUEST_U32(d + 0x3Cu) = 0x3F800000u;
    g_eax = GUEST_U32(s + 0x1Cu);
    g_edx = GUEST_U32(s + 0x2Cu);
    guest_return(0);
}

int leaves_writes_ecx_40(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x40); }

/* 0x0010E490: allocate from the free list at +0xCCC (allocations counted
 * in +0xCB8): *kind (argument 0) := 10, *out (argument 1) := the node.
 * eax = the node. ret 8. */
void leaves_glue_pool_ccc_take(void)
{
    uint32_t s = g_ecx, p;
    GUEST_U32(guest_arg(0)) = 10;
    GUEST_U32(s + 0xCB8u) = GUEST_U32(s + 0xCB8u) + 1u;
    p = GUEST_U32(s + 0xCCCu);
    g_edx = GUEST_U32(p);
    GUEST_U32(s + 0xCCCu) = g_edx;
    g_ecx = guest_arg(1);
    GUEST_U32(g_ecx) = p;
    g_eax = p;
    guest_return(8);
}

int leaves_writes_pool_ccc_take(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(0), 4);
    n = leaves_add_range(out, max, n, guest_arg(1), 4);
    n = leaves_add_range(out, max, n, g_ecx + 0xCB8u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xCCCu, 4);
}

/* 0x00113920: +0x00, +0x04 := the two arguments. eax = the first. ret 8. */
void leaves_glue_set_pair_0(void)
{
    g_eax = guest_arg(0);
    g_edx = guest_arg(1);
    GUEST_U32(g_ecx) = g_eax;
    GUEST_U32(g_ecx + 4u) = g_edx;
    guest_return(8);
}

/* 0x00114530: {-2, -2}. eax = this. */
void leaves_glue_init_minus2_pair(void)
{
    GUEST_U32(g_ecx) = 0xFFFFFFFEu;
    GUEST_U32(g_ecx + 4u) = 0xFFFFFFFEu;
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x00117420: erase a node (argument 1) of this pooled list (see
 * list_drop_last, 0x000FD7A0): unlink, clear, onto the free list; *out
 * (argument 0) := its old next. eax = out. ret 8. */
void leaves_glue_list_erase_pooled(void)
{
    uint32_t l = g_ecx, out = guest_arg(0), node = guest_arg(1);
    uint32_t next = GUEST_U32(node), prev = GUEST_U32(node + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(node) = 0;
    GUEST_U32(node + 4u) = 0;
    GUEST_U32(l + 0x0Cu) = GUEST_U32(l + 0x0Cu) - 1u;
    GUEST_U32(node) = GUEST_U32(l + 0x20u);
    GUEST_U32(l + 0x20u) = node;
    GUEST_U32(l + 0x24u) = GUEST_U32(l + 0x24u) - 1u;
    GUEST_U32(out) = next;
    g_edx = next;
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_erase_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = guest_arg(1);
    int n = leaves_add_range(out, max, 0, node, 8);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, l + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, l + 0x20u, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x0012FB20: the value paired with a key (argument): its index in the
 * dword array {+0x48, count +0x4C} selects from the array at +0x88; 0 when
 * absent. ret 4. */
void leaves_glue_lookup_paired_48(void)
{
    uint32_t s = g_ecx, key = guest_arg(0), data = GUEST_U32(s + 0x48u);
    int32_t n = (int32_t)GUEST_U32(s + 0x4Cu);
    g_eax = 0;
    for (int32_t i = 0; i < n; i++)
        if (GUEST_U32(data + 4u * (uint32_t)i) == key) {
            g_ecx = GUEST_U32(s + 0x88u);
            g_eax = GUEST_U32(g_ecx + 4u * (uint32_t)i);
            break;
        }
    guest_return(4);
}

/* 0x00165540: copy constructor of the transform node (construct_23a35c,
 * 0x00165160): vtables 0x00230CB4 then 0x0023A35C, reference count 1,
 * +0x08 := src +0x00, +0x10..+0x4F := src +0x10..+0x4F, parent +0x0C :=
 * src +0x04, whose count goes up. eax = this. ret 4. */
void leaves_glue_copy_construct_23a35c(void)
{
    uint32_t d = g_ecx, s = guest_arg(0), parent;
    GUEST_U32(d) = 0x00230CB4u;
    *GUEST(uint16_t, d + 6u) = 1;
    g_edx = GUEST_U32(s);
    GUEST_U32(d + 8u) = g_edx;
    GUEST_U32(d) = 0x0023A35Cu;
    copy_dwords(d + 0x10u, s + 0x10u, 16);
    parent = GUEST_U32(s + 4u);
    GUEST_U32(d + 0x0Cu) = parent;
    *GUEST(uint16_t, parent + 6u) = (uint16_t)(*GUEST(uint16_t, parent + 6u) + 1u);
    g_ecx = parent;
    g_eax = d;
    guest_return(4);
}

int leaves_writes_copy_construct_23a35c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x50);
    return leaves_add_range(out, max, n, GUEST_U32(guest_arg(0) + 4u) + 6u, 2);
}

/* 0x0016AEB0: reset: words +0x24, +0x2A, +0x30, +0x36, +0x3C, +0x42,
 * +0x48, +0x4E := 0, +0x50, +0x54 := 0, byte +0x58 := 0. eax = this. */
void leaves_glue_reset_16aeb0(void)
{
    static const uint8_t words[] = { 0x24, 0x2A, 0x30, 0x36, 0x3C, 0x42, 0x48, 0x4E };
    uint32_t d = g_ecx;
    for (unsigned i = 0; i < sizeof words; i++)
        *GUEST(uint16_t, d + words[i]) = 0;
    GUEST_U32(d + 0x54u) = 0;
    GUEST_U32(d + 0x50u) = 0;
    *GUEST(uint8_t, d + 0x58u) = 0;
    g_eax = d;
    g_ecx = 0;
    g_edx = d + 0x44u;
    guest_return(0);
}

int leaves_writes_ecx_24_35(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x24u, 0x35); }

/* 0x000381C0: constructor (a*, b*): +0x00 := *a, vtable 0x00228A30 at
 * +0x04, +0x08..+0x18 := b +0x04..+0x14. eax = this. ret 8. */
void leaves_glue_construct_228a30_copy(void)
{
    uint32_t d = g_ecx, b = guest_arg(1);
    GUEST_U32(d) = GUEST_U32(guest_arg(0));
    GUEST_U32(d + 4u) = 0x00228A30u;
    copy_dwords(d + 8u, b + 4u, 5);
    g_edx = GUEST_U32(b + 0x10u);
    g_ecx = GUEST_U32(b + 0x14u);
    g_eax = d;
    guest_return(8);
}

int leaves_writes_ecx_1c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1C); }

/* 0x0003A410: constructor, vtable 0x00228A30, +0x04..+0x14 := the five
 * arguments. eax = this. ret 20. */
void leaves_glue_construct_228a30(void)
{
    uint32_t d = g_ecx;
    for (uint32_t i = 0; i < 5; i++)
        GUEST_U32(d + 4u + 4u * i) = guest_arg(i);
    GUEST_U32(d) = 0x00228A30u;
    g_edx = guest_arg(3);
    g_ecx = guest_arg(4);
    g_eax = d;
    guest_return(20);
}

/* ------------------------------------------------------------ batch 33 */

/* 0x00052F00: bit 10 of the +0x08 of the +0x4C object, or 0 without one. */
void leaves_glue_flag_4c_8_bit10(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x4Cu);
    g_eax = p ? (GUEST_U32(p + 8u) >> 10) & 1u : 0u;
    guest_return(0);
}

/* 0x00059530: set (byte argument 0) or clear the bits of the mask (argument
 * 1) in +0x10. eax = the mask when setting, the new flags when clearing.
 * ret 8. */
void leaves_glue_flags_10_update(void)
{
    uint32_t s = g_ecx, mask = guest_arg(1);
    if (*GUEST(uint8_t, g_esp + 4u)) {
        g_edx = GUEST_U32(s + 0x10u) | mask;
        GUEST_U32(s + 0x10u) = g_edx;
        g_eax = mask;
    } else {
        g_edx = ~mask;
        g_eax = GUEST_U32(s + 0x10u) & ~mask;
        GUEST_U32(s + 0x10u) = g_eax;
    }
    guest_return(8);
}

int leaves_writes_ecx_10_4b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 4); }

/* 0x0005AEA0: erase [first, last) (element addresses; arguments) from an
 * inline array of 8-byte elements {count +0x00, elements from +0x04}: the
 * tail moves down, count -= removed (counts from byte differences shifted
 * right arithmetically, as in u16_array_erase). eax = the new count.
 * ret 8. */
void leaves_glue_array8_erase(void)
{
    uint32_t a = g_ecx, first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(a) * 8u - last + a + 4u) >> 3;
    int32_t removed = (int32_t)(last - first) >> 3;
    int32_t idx = (int32_t)(first - a - 4u) >> 3;
    uint32_t dst = a + (uint32_t)idx * 8u + 4u, src = a + (uint32_t)(idx + removed) * 8u + 4u;
    for (; n > 0; n--, dst += 8u, src += 8u)
        copy_dwords(dst, src, 2);
    GUEST_U32(a) = GUEST_U32(a) - (uint32_t)removed;
    g_eax = GUEST_U32(a);
    guest_return(8);
}

int leaves_writes_array8_erase(GuestRange *out, int max)
{
    uint32_t a = g_ecx, first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(a) * 8u - last + a + 4u) >> 3;
    int32_t idx = (int32_t)(first - a - 4u) >> 3;
    int k = leaves_add_range(out, max, 0, a, 4);
    if (n > 0) {
        if (n > 6 * 64)
            return -1;
        k = leaves_add_range(out, max, k, a + (uint32_t)idx * 8u + 4u, (uint32_t)n * 8u);
    }
    return k;
}

/* 0x000824D0: constructor (owner, a, b, c; arguments), vtable 0x0022D5E8:
 * +0x04 := owner +0x12C, +0x08 := owner, +0x30/+0x34 := a/b, +0x68 := c;
 * +0x24/+0x28 := -FLT_MAX, +0x44/+0x54 := -2; an empty list at +0x58
 * {self, self, 0}; the other fields up to +0x64 zero. eax = this. ret 16. */
void leaves_glue_construct_22d5e8(void)
{
    uint32_t d = g_ecx, owner = guest_arg(0), l = d + 0x58u;
    GUEST_U32(d) = 0x0022D5E8u;
    GUEST_U32(d + 4u) = GUEST_U32(owner + 0x12Cu);
    GUEST_U32(d + 8u) = owner;
    for (uint32_t off = 0x0C; off <= 0x20u; off += 4u)
        GUEST_U32(d + off) = 0;
    *GUEST(uint8_t, d + 0x2Cu) = 0;
    *GUEST(uint8_t, d + 0x2Du) = 0;
    GUEST_U32(d + 0x24u) = 0xFF7FFFFFu;
    GUEST_U32(d + 0x28u) = 0xFF7FFFFFu;
    GUEST_U32(d + 0x30u) = guest_arg(1);
    GUEST_U32(d + 0x34u) = guest_arg(2);
    GUEST_U32(d + 0x38u) = 0;
    GUEST_U32(d + 0x3Cu) = 0;
    *GUEST(uint8_t, d + 0x40u) = 0;
    GUEST_U32(d + 0x44u) = 0xFFFFFFFEu;
    GUEST_U32(d + 0x54u) = 0xFFFFFFFEu;
    GUEST_U32(d + 0x48u) = 0;
    GUEST_U32(d + 0x4Cu) = 0;
    *GUEST(uint8_t, d + 0x50u) = 0;
    GUEST_U32(l) = l;
    GUEST_U32(l + 4u) = l;
    GUEST_U32(l + 8u) = 0;
    GUEST_U32(d + 0x64u) = 0;
    g_ecx = guest_arg(3);
    GUEST_U32(d + 0x68u) = g_ecx;
    g_edx = l;
    g_eax = d;
    guest_return(16);
}

int leaves_writes_ecx_6c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x6C); }

/* 0x00088590: flag (byte +0x04 := 1) the 16-byte record at +0x24 whose id
 * is the argument (count +0x20). eax = its offset (index * 16), or the
 * index reached when absent. ret 4. */
static int32_t rec16_24_find(uint32_t s, uint32_t id)
{
    int32_t n = (int32_t)GUEST_U32(s + 0x20u), i;
    for (i = 0; i < n; i++)
        if (GUEST_U32(s + 0x24u + 16u * (uint32_t)i) == id)
            return i;
    return -1 - (n > 0 ? n : 0);
}

void leaves_glue_rec16_24_flag(void)
{
    int32_t i = rec16_24_find(g_ecx, guest_arg(0));
    if (i >= 0) {
        g_eax = (uint32_t)i << 4;
        *GUEST(uint8_t, g_eax + g_ecx + 0x28u) = 1;
    } else {
        g_eax = (uint32_t)(-1 - i);
    }
    guest_return(4);
}

int leaves_writes_rec16_24_flag(GuestRange *out, int max)
{
    int32_t i = rec16_24_find(g_ecx, guest_arg(0));
    return i < 0 ? 0 : leaves_add_range(out, max, 0, g_ecx + 0x28u + 16u * (uint32_t)i, 1);
}

/* 0x0008B3A0: set up three fixed-size pools in this object: {used 0, size,
 * base, flag 1} descriptors at +0x3A40.. for 0x400 at this+0, 0x180 at
 * +0x2000, 0x80 at +0x3200 and 8 at +0x3800. eax = this. */
void leaves_glue_pools_3a40_init(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 0x3A40u) = 0;
    GUEST_U32(d + 0x3A44u) = 0;
    GUEST_U32(d + 0x3A48u) = 0;
    GUEST_U32(d + 0x3A50u) = 0;
    GUEST_U32(d + 0x3A54u) = 0x400u;
    GUEST_U32(d + 0x3A58u) = d;
    *GUEST(uint8_t, d + 0x3A4Cu) = 1;
    GUEST_U32(d + 0x3A60u) = 0;
    *GUEST(uint8_t, d + 0x3A5Cu) = 1;
    GUEST_U32(d + 0x3A64u) = 0x180u;
    GUEST_U32(d + 0x3A68u) = d + 0x2000u;
    GUEST_U32(d + 0x3A70u) = 0;
    *GUEST(uint8_t, d + 0x3A6Cu) = 1;
    GUEST_U32(d + 0x3A74u) = 0x80u;
    GUEST_U32(d + 0x3A78u) = d + 0x3200u;
    GUEST_U32(d + 0x3A80u) = 0;
    *GUEST(uint8_t, d + 0x3A7Cu) = 1;
    GUEST_U32(d + 0x3A84u) = 8;
    GUEST_U32(d + 0x3A88u) = d + 0x3800u;
    g_edx = (g_edx & ~0xFFu) | 1u;
    g_ecx = d + 0x3800u;
    g_eax = d;
    guest_return(0);
}

int leaves_writes_ecx_3a40_4c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x3A40u, 0x4C); }

/* 0x00096930: binary search a sorted dword array {count +0x00, data +0x04}
 * for *key (argument 1), unsigned; *out (argument 0) := the element's
 * address, or the end. eax = out. ret 8. */
static uint32_t bsearch_u32(uint32_t a, uint32_t key)
{
    int32_t n = (int32_t)GUEST_U32(a), lo = 0, hi = n - 1;
    while (lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        uint32_t v = GUEST_U32(a + 4u * (uint32_t)mid + 4u);
        if (v > key)
            hi = mid - 1;
        else if (v < key)
            lo = mid + 1;
        else
            return a + 4u * (uint32_t)mid + 4u;
    }
    return a + 4u * (uint32_t)n + 4u;
}

void leaves_glue_bsearch_u32(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = bsearch_u32(g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* 0x00097C00: bytes +0x34 and +0x37 := 0. al = 0. */
void leaves_glue_clear_34_37(void)
{
    *GUEST(uint8_t, g_ecx + 0x34u) = 0;
    *GUEST(uint8_t, g_ecx + 0x37u) = 0;
    g_eax &= ~0xFFu;
    guest_return(0);
}

int leaves_writes_ecx_34_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x34u, 4); }

/* 0x000B9660: the index of the first non-zero dword in the array {data
 * +0x00, last index +0x08}, or last + 1 when all are zero (0 for a negative
 * last index). */
void leaves_glue_first_nonzero_index(void)
{
    int32_t last = (int32_t)GUEST_U32(g_ecx + 8u), i = 0;
    g_edx = (uint32_t)last;
    if (last >= 0) {
        uint32_t p = GUEST_U32(g_ecx);
        while (GUEST_U32(p + 4u * (uint32_t)i) == 0) {
            i++;
            if (i > last)
                break;
        }
        g_ecx = p + 4u * (uint32_t)i;
    }
    g_eax = (uint32_t)i;
    guest_return(0);
}

/* 0x000BB6E0: +0xE0 := the 16 bytes at the argument. eax = it. ret 4. */
void leaves_glue_set_vec4_e0(void)
{
    uint32_t src = guest_arg(0);
    copy_dwords(g_ecx + 0xE0u, src, 4);
    g_eax = src;
    guest_return(4);
}

/* 0x000D7610: exchange the +0x44 of the object *0x00250A5C with ecx:
 * returns the old value. */
void leaves_glue_exchange_250a5c_44(void)
{
    g_edx = GUEST_U32(0x00250A5Cu);
    g_eax = GUEST_U32(g_edx + 0x44u);
    GUEST_U32(g_edx + 0x44u) = g_ecx;
    guest_return(0);
}

int leaves_writes_exchange_250a5c_44(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(0x00250A5Cu) + 0x44u, 4);
}

/* 0x000D81F0: the start (+0x24) of the span object *0x00250A9C when cl is
 * set, else its end (+0x28; computed as (end - start) + start). */
void leaves_glue_global_250a9c_edge(void)
{
    uint32_t g = GUEST_U32(0x00250A9Cu);
    if (g_ecx & 0xFFu) {
        g_eax = GUEST_U32(g + 0x24u);
    } else {
        g_ecx = g;
        g_edx = GUEST_U32(g + 0x24u);
        g_eax = (GUEST_U32(g + 0x28u) - g_edx) + g_edx;
    }
    guest_return(0);
}

/* 0x000D94E0: tear down: vtable 0x0023389C; unlink the entry *0x00250AE8
 * from its list (clearing its three link dwords; count 0x00250AF4 down)
 * and clear the byte +0x04. eax = the entry. */
void leaves_glue_teardown_23389c(void)
{
    uint32_t d = g_ecx, e, next, prev;
    GUEST_U32(d) = 0x0023389Cu;
    e = GUEST_U32(0x00250AE8u);
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    GUEST_U32(prev) = next;
    GUEST_U32(next + 4u) = prev;
    GUEST_U32(e) = 0;
    GUEST_U32(e + 4u) = 0;
    GUEST_U32(e + 8u) = 0;
    GUEST_U32(0x00250AF4u) = GUEST_U32(0x00250AF4u) - 1u;
    *GUEST(uint8_t, d + 4u) = 0;
    g_edx = 0;
    g_eax = e;
    guest_return(0);
}

int leaves_writes_teardown_23389c(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(0x00250AE8u);
    int n = leaves_add_range(out, max, 0, g_ecx, 5);
    n = leaves_add_range(out, max, n, e, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(e + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(e) + 4u, 4);
    return leaves_add_range(out, max, n, 0x00250AF4u, 4);
}

/* 0x000E7810: default constructor, vtable 0x0023417C: +0x04..+0x0C := 0,
 * word +0x18 := 0. eax = this. */
void leaves_glue_construct_23417c(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d) = 0x0023417Cu;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    *GUEST(uint16_t, d + 0x18u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

/* 0x000FF110: whether this one's (index +0x00) 0x248-byte record in
 * *0x00258544 has a non-zero +0x08; al only, over the low bytes of
 * index * 0x248. */
void leaves_glue_record_248_has_8(void)
{
    uint32_t off = GUEST_U32(g_ecx) * 0x248u;
    g_edx = GUEST_U32(RECORD_248_TABLE);
    g_ecx = GUEST_U32(off + g_edx + 8u) != 0;
    g_eax = (off & ~0xFFu) | g_ecx;
    guest_return(0);
}

/* 0x00163BA0: constructor from a descriptor {id, vectors, count}: vtables
 * 0x00230CB4 then 0x0023A1F8, reference count 1, +0x08 := id, +0x0C :=
 * count, and the count 16-byte vectors copied to +0x10 (the count re-read
 * from +0x0C each step). eax = this. ret 4. */
void leaves_glue_construct_23a1f8(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    GUEST_U32(d) = 0x00230CB4u;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = GUEST_U32(s);
    GUEST_U32(d) = 0x0023A1F8u;
    g_ecx = GUEST_U32(s + 8u);
    GUEST_U32(d + 0x0Cu) = g_ecx;
    if ((int32_t)g_ecx > 0) {
        int32_t i = 0;
        do {
            copy_dwords(d + 0x10u + 16u * (uint32_t)i, GUEST_U32(s + 4u) + 16u * (uint32_t)i, 4);
            i++;
        } while (i < (int32_t)GUEST_U32(d + 0x0Cu));
        g_ecx = (uint32_t)i * 16u;
        g_edx = d + 0x10u + (uint32_t)i * 16u;
    }
    g_eax = d;
    guest_return(4);
}

int leaves_writes_construct_23a1f8(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(guest_arg(0) + 8u);
    if (n > 200)
        return -1;
    return leaves_add_range(out, max, 0, g_ecx, 0x10u + (n > 0 ? (uint32_t)n * 16u : 0u));
}

/* ------------------------------------------------------------ batch 34 */

/* 0x0017BEC0 (object in eax, n in edx, table in esi): store n at the
 * object's +0x04 and, for n > 1, fill a twiddle table of n floats with
 * h = n >> 1 and step s = (float)(K / h) (K at 0x00225C8C), x87 throughout:
 * table[0] = cos(h s), table[h] = that * the constant at 0x00225C3C, and
 * for i = 1 .. h-1: table[i] = cos(i s) * D, table[n - i] = sin(i s) * D
 * (D the double at 0x00238F40). eax = the last loop count. */
void leaves_glue_twiddle_table(void)
{
    uint32_t obj = g_eax, tab = g_esi;
    int32_t n = (int32_t)g_edx;
    GUEST_U32(obj + 4u) = (uint32_t)n;
    if (n > 1) {
        int32_t h = n >> 1, i = 1;
        double hd = (double)h;
        float s = (float)x87_round(*GUEST(float, 0x00225C8Cu) / hd);
        double c = x87_fcos(x87_round(hd * s));
        double d = *GUEST(double, 0x00238F40u);
        *GUEST(float, tab) = (float)c;
        *GUEST(float, tab + 4u * (uint32_t)h) = (float)x87_round(c * *GUEST(float, 0x00225C3Cu));
        g_ecx = (uint32_t)h;
        if (h > 1) {
            for (; i < h; i++) {
                double a = x87_round((double)i * s);
                *GUEST(float, tab + 4u * (uint32_t)i) = (float)x87_round(x87_fcos(a) * d);
                *GUEST(float, tab + 4u * (uint32_t)(n - i)) = (float)x87_round(x87_fsin(a) * d);
            }
            g_edx = tab + 4u * (uint32_t)(n - h) - 4u;
        }
        g_eax = (uint32_t)i;
        GUEST_U32(g_esp - 4u) = (uint32_t)i;          /* the int temp, as left */
        *GUEST(float, g_esp - 8u) = s;
    }
    guest_return(0);
}

int leaves_writes_twiddle_table(GuestRange *out, int max)
{
    int32_t n = (int32_t)g_edx;
    int k = leaves_add_range(out, max, 0, g_eax + 4u, 4);
    if (n <= 1)
        return k;
    if (n > 6 * 128)
        return -1;
    return leaves_add_range(out, max, k, g_esi, (uint32_t)n * 4u);
}

/* 0x00017EA0: clamp x (argument 0) to [lo, hi] (arguments 1, 2) by x87
 * compares: max(x, lo) (x when unordered), then hi when above it. ST0.
 * ret 12. */
void leaves_glue_clamp_17ea0(void)
{
    double x = *GUEST(float, g_esp + 4u), lo = *GUEST(float, g_esp + 8u);
    double hi = *GUEST(float, g_esp + 12u), m;
    uint16_t cc, sw;
    m = ((x87_compare(x, lo) & (X87_C0 | X87_C2)) == X87_C0) ? lo : x;
    g_fp_top = (g_fp_top + 7) & 7;           /* m is on the stack at the second compare */
    g_fp_stack[g_fp_top] = m;
    cc = x87_compare(m, hi);
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    if (!(cc & (X87_C0 | X87_C3)))
        m = hi;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(12);
    guest_return_st0(m);
}

/* 0x0001E7E0: clear bit 2 of the +0x0C of every object in the array of
 * 8-byte entries {object, -} at +0x14 (count +0x0C, re-read every step);
 * null objects are skipped. */
void leaves_glue_clear_bit2_entries(void)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x14u);
    while (e != GUEST_U32(s + 0x14u) + GUEST_U32(s + 0x0Cu) * 8u) {
        uint32_t o = GUEST_U32(e);
        if (o)
            GUEST_U32(o + 0x0Cu) &= ~4u;
        e += 8u;
    }
    g_edx = e;
    g_eax = e;
    guest_return(0);
}

int leaves_writes_clear_bit2_entries(GuestRange *out, int max)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x14u), end = e + GUEST_U32(s + 0x0Cu) * 8u;
    int n = 0;
    for (; e != end; e += 8u) {
        uint32_t o = GUEST_U32(e);
        if (o) {
            n = leaves_add_range(out, max, n, o + 0x0Cu, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
}

/* 0x0004C0B0: constructor: +0x00..+0x08 := the vector at 0x00278BEC; then
 * three identity rows {arg, 0, 0, 0, 1.0}-style: +0x0C/+0x24/+0x3C := the
 * argument, +0x20/+0x38/+0x50 := 1.0, the dwords between zero. eax = this.
 * ret 4. */
void leaves_glue_construct_4c0b0(void)
{
    uint32_t d = g_ecx, a = guest_arg(0);
    copy_dwords(d, 0x00278BECu, 3);
    for (uint32_t off = 0x0C; off <= 0x50u; off += 4u)
        GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x0Cu) = a;
    GUEST_U32(d + 0x24u) = a;
    GUEST_U32(d + 0x3Cu) = a;
    GUEST_U32(d + 0x20u) = 0x3F800000u;
    GUEST_U32(d + 0x38u) = 0x3F800000u;
    GUEST_U32(d + 0x50u) = 0x3F800000u;
    g_eax = d;
    g_ecx = 0;
    g_edx = a;
    guest_return(4);
}

int leaves_writes_ecx_54(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x54); }

/* 0x0004EC30: constructor: +0x00 := the argument, +0x04..+0x18 := 0, byte
 * +0x1C := 0. eax = this. ret 4. */
void leaves_glue_construct_owner_1d(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = guest_arg(0);
    for (uint32_t off = 4; off <= 0x18u; off += 4u)
        GUEST_U32(d + off) = 0;
    *GUEST(uint8_t, d + 0x1Cu) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(4);
}

int leaves_writes_ecx_1d(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1D); }

/* 0x0004F590: the float +0x34 of the +0x30 object, or the default at
 * 0x00229A48 without one. ST0. */
void leaves_glue_float_30_34_or_default(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x30u);
    g_eax = p;
    guest_return(0);
    guest_return_st0(*GUEST(float, p ? p + 0x34u : 0x00229A48u));
}

/* 0x000508B0: bit 0 of the +0x08 of the +0x4C object, or 0 without one. */
void leaves_glue_flag_4c_8_bit0(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x4Cu);
    g_eax = p ? GUEST_U32(p + 8u) & 1u : 0u;
    guest_return(0);
}

/* 0x00050920: bit 2 of the +0x08 of the +0x4C object, or 0 without one. */
void leaves_glue_flag_4c_8_bit2(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x4Cu);
    g_eax = p ? (GUEST_U32(p + 8u) >> 2) & 1u : 0u;
    guest_return(0);
}

/* 0x0005AC50: progress: 0.0 when +0x04 equals +0x10, else the integer
 * +0x60 divided by the integer +0x58 on the x87. ST0. */
void leaves_glue_progress_60_58(void)
{
    uint32_t s = g_ecx;
    double r;
    g_eax = GUEST_U32(s + 4u);
    if (g_eax == GUEST_U32(s + 0x10u))
        r = CONST_225C20_F;
    else
        r = x87_round((double)(int32_t)GUEST_U32(s + 0x60u) / (double)(int32_t)GUEST_U32(s + 0x58u));
    guest_return(0);
    guest_return_st0(r);
}

/* ------------------------------------------------------------ batch 35 */

/* 0x0005AC70: +0x14 and +0x18 := the argument. eax = it. ret 4. */
void leaves_glue_set_14_18(void)
{
    g_eax = g_edx = guest_arg(0);
    GUEST_U32(g_ecx + 0x14u) = g_eax;
    GUEST_U32(g_ecx + 0x18u) = g_eax;
    guest_return(4);
}

/* 0x0005AC80: +0x1C and +0x20 := the argument. eax = it. ret 4. */
void leaves_glue_set_1c_20(void)
{
    g_eax = g_edx = guest_arg(0);
    GUEST_U32(g_ecx + 0x1Cu) = g_eax;
    GUEST_U32(g_ecx + 0x20u) = g_eax;
    guest_return(4);
}

int leaves_writes_ecx_1c_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x1Cu, 8); }
int leaves_writes_ecx_14_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x14u, 8); }

/* 0x00063D90: hand a value (argument) and +0x20 to every child in the
 * pointer array {+0x5C, count +0x54} (child +0x04/+0x08) and keep them in
 * +0x60/+0x64. eax = the value. ret 4. */
void leaves_glue_broadcast_to_children(void)
{
    uint32_t s = g_ecx, v = guest_arg(0);
    for (uint32_t e = GUEST_U32(s + 0x5Cu);
         e != GUEST_U32(s + 0x5Cu) + GUEST_U32(s + 0x54u) * 4u; e += 4u) {
        GUEST_U32(GUEST_U32(e) + 4u) = v;
        GUEST_U32(GUEST_U32(e) + 8u) = GUEST_U32(s + 0x20u);
    }
    g_edx = GUEST_U32(s + 0x20u);
    GUEST_U32(s + 0x60u) = v;
    GUEST_U32(s + 0x64u) = g_edx;
    g_eax = v;
    guest_return(4);
}

int leaves_writes_broadcast_to_children(GuestRange *out, int max)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x5Cu), end = e + GUEST_U32(s + 0x54u) * 4u;
    int n = leaves_add_range(out, max, 0, s + 0x60u, 8);
    for (; e != end; e += 4u) {
        n = leaves_add_range(out, max, n, GUEST_U32(e) + 4u, 8);
        if (n < 0)
            return -1;
    }
    return n;
}

/* 0x0006ACC0: the +0x44 object of *0x002487A8 when its byte +0xC8 is set,
 * else 0. */
void leaves_glue_active_44_of_2487a8(void)
{
    uint32_t p = GUEST_U32(GUEST_U32(0x002487A8u) + 0x44u);
    if (p) {
        uint8_t b = *GUEST(uint8_t, p + 0xC8u);
        g_ecx = (g_ecx & ~0xFFu) | b;
        if (!b)
            p = 0;
    }
    g_eax = p;
    guest_return(0);
}

/* 0x000899E0: default constructor, vtable 0x0022E980, +0x04 := 0. eax =
 * this. */
void leaves_glue_construct_22e980(void)
{
    GUEST_U32(g_ecx) = 0x0022E980u;
    GUEST_U32(g_ecx + 4u) = 0;
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x0009D2B0: {0, 0, 0, 1.0, 0} (an unused argument). eax = this.
 * ret 4. */
void leaves_glue_init_9d2b0(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d) = 0;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 0x0Cu) = 0x3F800000u;
    GUEST_U32(d + 0x10u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(4);
}

int leaves_writes_ecx_14(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x14); }

/* 0x000A6FA0: constructor: +0x00..+0x08 := the 12 bytes at the argument,
 * +0x0C := 0, +0x10 := -1. eax = this. ret 4. */
void leaves_glue_construct_vec3_tag(void)
{
    uint32_t d = g_ecx, s = guest_arg(0);
    copy_dwords(d, s, 3);
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 0xFFFFFFFFu;
    g_edx = GUEST_U32(s + 4u);
    g_ecx = GUEST_U32(s + 8u);
    g_eax = d;
    guest_return(4);
}

/* 0x000C0BE0: default constructor, vtable 0x00231B98, reference count 1.
 * eax = this. */
void leaves_glue_construct_231b98(void)
{
    *GUEST(uint16_t, g_ecx + 6u) = 1;
    GUEST_U32(g_ecx) = 0x00231B98u;
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x000D8380: {0, -1, 0, 0, 0, 0}. eax = 0. */
void leaves_glue_init_d8380(void)
{
    uint32_t d = g_ecx;
    GUEST_U32(d + 4u) = 0xFFFFFFFFu;
    GUEST_U32(d) = 0;
    for (uint32_t off = 8; off <= 0x14u; off += 4u)
        GUEST_U32(d + off) = 0;
    g_eax = 0;
    guest_return(0);
}

/* 0x000D9B30: bit 0 of the flags +0x30 of the object *0x00250B00 := bit 0
 * of ecx; al = the old bit (eax's upper bytes kept). */
void leaves_glue_global_250b00_bit0(void)
{
    uint32_t g = GUEST_U32(0x00250B00u), old = GUEST_U32(g + 0x30u);
    g_ecx = (g_ecx ^ old) & 1u;
    GUEST_U32(g + 0x30u) = old ^ g_ecx;
    g_edx = g;
    g_eax = (g_eax & ~0xFFu) | (old & 1u);
    guest_return(0);
}

int leaves_writes_global_250b00_30(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(0x00250B00u) + 0x30u, 4);
}

/* 0x000D9B50: bit 1 of the same flags := bit 0 of cl; eax = old >> 1 with
 * al reduced to its bit 0. */
void leaves_glue_global_250b00_bit1(void)
{
    uint32_t g = GUEST_U32(0x00250B00u), old = GUEST_U32(g + 0x30u);
    g_ecx = ((((g_ecx & 0xFFu) << 1) ^ old) & 2u) ^ old;
    GUEST_U32(g + 0x30u) = g_ecx;
    g_edx = old;
    g_eax = ((old >> 1) & ~0xFFu) | ((old >> 1) & 1u);
    guest_return(0);
}

/* 0x000D9BD0: exchange the byte +0x34 of the object *0x00250B00 with cl;
 * al = the old byte. */
void leaves_glue_global_250b00_byte34(void)
{
    g_edx = GUEST_U32(0x00250B00u);
    g_eax = (g_eax & ~0xFFu) | *GUEST(uint8_t, g_edx + 0x34u);
    *GUEST(uint8_t, g_edx + 0x34u) = (uint8_t)g_ecx;
    guest_return(0);
}

int leaves_writes_global_250b00_34(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(0x00250B00u) + 0x34u, 1);
}

/* 0x000DAB00: reset to the 0x00233A40 class: +0x04 := 0.0, +0x08..+0x10
 * and +0x18 := 0, bit 0 of +0x14 cleared. eax = this. */
void leaves_glue_reset_233a40(void)
{
    uint32_t d = g_ecx;
    g_edx = GUEST_U32(d + 0x14u) & ~1u;
    GUEST_U32(d) = 0x00233A40u;
    GUEST_U32(d + 4u) = 0;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d + 0x0Cu) = 0;
    GUEST_U32(d + 0x10u) = 0;
    GUEST_U32(d + 0x14u) = g_edx;
    GUEST_U32(d + 0x18u) = 0;
    g_eax = d;
    g_ecx = 0;
    guest_return(0);
}

/* 0x000F8230: select ecx into 0x00285D18, resetting 0x00285D1C when it
 * changes. eax untouched. */
void leaves_glue_select_285d18(void)
{
    if (GUEST_U32(0x00285D18u) != g_ecx) {
        GUEST_U32(0x00285D18u) = g_ecx;
        GUEST_U32(0x00285D1Cu) = 0;
    }
    guest_return(0);
}

int leaves_writes_select_285d18(GuestRange *out, int max) { return leaves_add_range(out, max, 0, 0x00285D18u, 8); }

/* 0x0010DA70: vertex_size (0x0010DAC0) without bit 9. */
void leaves_glue_vertex_size_9(void)
{
    static const uint8_t sizes[9] = { 4, 16, 4, 16, 20, 20, 20, 20, 4 };
    uint32_t f = GUEST_U32(g_ecx), sz = 0;
    for (int i = 0; i < 9; i++)
        if (f & (1u << i))
            sz += sizes[i];
    g_ecx = f;
    g_eax = sz;
    guest_return(0);
}

/* 0x00113EC0: the larger of the argument's float +0x04 (a) and this one's
 * +0x08 (b) by an x87 compare (b when equal or unordered). b is stored over
 * the argument slot through the x87 first. ST0. ret 4. */
void leaves_glue_max_4_8(void)
{
    double a = *GUEST(float, guest_arg(0) + 4u);
    float b = x87_float_copy(*GUEST(float, g_ecx + 8u));
    uint16_t cc, sw;
    *GUEST(float, g_esp + 4u) = b;
    g_fp_top = (g_fp_top + 7) & 7;           /* a stays on the stack at the compare */
    g_fp_stack[g_fp_top] = a;
    cc = x87_compare((double)b, a);
    sw = x87_status_word();
    g_fp_top = (g_fp_top + 1) & 7;
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
    guest_return_st0(((cc & (X87_C0 | X87_C2)) == X87_C0) ? a : (double)b);
}

/* 0x00135E80: the byte counter +0x28 (returned, zero-extended) steps up,
 * wrapping from 63 to 1. */
void leaves_glue_counter_28_next(void)
{
    uint8_t old = *GUEST(uint8_t, g_ecx + 0x28u), nx = (uint8_t)(old + 1u);
    g_edx = (g_edx & ~0xFFu) | nx;
    *GUEST(uint8_t, g_ecx + 0x28u) = nx < 0x40u ? nx : 1u;
    g_eax = old;
    guest_return(0);
}

int leaves_writes_ecx_28_1(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x28u, 1); }

/* 0x00136170: constructor with an owner (argument), reference count 1:
 * four interface vtables at +0x08..+0x14 (bases stored first, then the
 * class's own: 0x00238090, 0x00238088, 0x00238080, 0x0023807C; 0x00238094
 * at +0x00); +0x1C..+0x24 := owner +0x210..+0x218, byte +0x28 := owner's
 * byte +0x218, +0x18 := owner. eax = this. ret 4. */
void leaves_glue_construct_238094(void)
{
    uint32_t d = g_ecx, o = guest_arg(0);
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = 0x002297B8u;
    GUEST_U32(d + 0x0Cu) = 0x00231620u;
    GUEST_U32(d + 0x10u) = 0x00231628u;
    GUEST_U32(d + 0x14u) = 0x002297B8u;
    GUEST_U32(d) = 0x00238094u;
    GUEST_U32(d + 8u) = 0x00238090u;
    GUEST_U32(d + 0x0Cu) = 0x00238088u;
    GUEST_U32(d + 0x10u) = 0x00238080u;
    GUEST_U32(d + 0x14u) = 0x0023807Cu;
    copy_dwords(d + 0x1Cu, o + 0x210u, 3);
    *GUEST(uint8_t, d + 0x28u) = *GUEST(uint8_t, o + 0x218u);
    GUEST_U32(d + 0x18u) = o;
    g_edx = GUEST_U32(o + 0x218u);
    g_ecx = o;
    g_eax = d;
    guest_return(4);
}

int leaves_writes_ecx_29(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x29); }
