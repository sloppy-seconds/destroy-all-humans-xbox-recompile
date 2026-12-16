/*
 * How an attached prop follows the node it hangs on.
 *
 * A prop (an object built by the prop base constructor 0x0010AE50 - the jetpack is
 * one, issues/041) is attached to a character by 0x0010E1B0, which puts the prop's
 * attachment sub-object (prop +0x14, vtable 0x00225C90) on the character's
 * attachment list with the node record it hangs from. Every frame 0x0010E0C0 walks
 * that list and calls each sub-object's vtable +0x0C with (the parent instance, the
 * node record). For props that slot is 0x001095C0, below.
 *
 * The objects, as far as this routine reaches into them:
 *
 *   attachment sub-object   prop +0x14; the prop itself is 0x14 before it, and the
 *                           prop's transform component (vtable 0x0022C8A0) is at
 *                           prop +0x18, 4 after it.
 *   parent instance         its first word is the root node record.
 *   node record             0xF0 bytes; +0x50 a 4x4 matrix, rows, translation in the
 *                           fourth row (+0x30 from the matrix). For the root it is the
 *                           instance in the world; for any other node it is the node
 *                           relative to the root.
 *
 * The prop's transform ends up in its animated instance (prop +0x28, the 0x58-byte
 * object 0x001092A0 builds): position at +0x2C, a quaternion at +0x38, a uniform scale
 * at +0x48, each setter or-ing a dirty bit into +0x4C (1, 2, 4). The setters are the
 * transform component's vtable +0x08 (0x00011630) and +0x0C (0x00011B80) and the
 * prop's vtable +0x4C (0x00011F40).
 */
#include "readable.h"

#include <stdint.h>
#include <string.h>

#define FN_MATRIX_MULTIPLY_VA 0x000D6480u /* ecx = out, edx = a, one arg b: out = a * b */
#define FN_SQRT_VA            0x000D4160u /* one float arg, the root in ST0 */
#define FN_MAT3_TO_QUAT_VA    0x000D5710u /* ecx = out quaternion, edx = matrix */

#define NODE_MATRIX           0x50u   /* node record: its 4x4 matrix */
#define MATRIX_TRANSLATION    0x30u   /* matrix: the fourth row */
#define SUB_TO_PROP           0x14u   /* attachment sub-object -> the prop */
#define SUB_TO_TRANSFORM      0x04u   /* attachment sub-object -> the transform component */
#define VT_SET_POSITION       0x08u   /* transform component: (position, 1) */
#define VT_SET_ROTATION       0x0Cu   /* transform component: (quaternion, 1) */
#define VT_SET_SCALE          0x4Cu   /* prop: (uniform scale) */
#define PROP_INSTANCE         0x28u   /* prop: its animated instance */

/* the setters as the prop classes install them; any other target is not declared */
#define SETTER_POSITION_VA    0x00011630u
#define SETTER_ROTATION_VA    0x00011B80u
#define SETTER_SCALE_VA       0x00011F40u
#define INSTANCE_XFORM        0x2Cu   /* instance: position, quaternion, scale, dirty bits */
#define INSTANCE_XFORM_BYTES  0x24u

static uint32_t bitsf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* a node record's matrix: 16 floats, rows */
typedef struct { float e[16]; } Matrix44;

static float matrix_at(uint32_t m, unsigned i) { return GUEST(Matrix44, m)->e[i]; }

static uint32_t vfunc(uint32_t obj, uint32_t slot)
{
    return GUEST_U32(GUEST_U32(obj) + slot);
}

/* the uniform scale: the length of the matrix's first row, summed in the order given */
static float row0_length(uint32_t m, int reverse)
{
    const double x2 = x87_mul(matrix_at(m, 0), matrix_at(m, 0));
    const double y2 = x87_mul(matrix_at(m, 1), matrix_at(m, 1));
    const double z2 = x87_mul(matrix_at(m, 2), matrix_at(m, 2));
    const float sum = (float)(reverse ? x87_add(x87_add(z2, y2), x2) : x87_add(x87_add(x2, y2), z2));
    guest_call(FN_SQRT_VA, 0, 0, 1, (const uint32_t[1]){ bitsf(sum) });
    return (float)guest_pop_st0();
}

/*
 * 0x001095C0 - put the prop where its node is. `scratch` is 0x50 bytes of guest memory
 * for the two temporaries the calls below are handed by address.
 *
 * The matrix is the node's own when the node is the parent's root, else the node's
 * matrix times the root's (node relative to root, then root in the world). From it the
 * prop gets, in this order: the translation row, a uniform scale - the first row's
 * length - and the rotation as a quaternion. The game sums the squares of the first
 * row in opposite orders on the two paths (x, y, z for the root; z, y, x for a
 * composed matrix); both are kept, because under the guest's precision control the
 * two sums need not round alike.
 */
void attach_follow_node(uint32_t sub, uint32_t parent, uint32_t node, uint32_t scratch)
{
    const uint32_t root = GUEST_U32(parent);
    const uint32_t transform = sub + SUB_TO_TRANSFORM;
    const uint32_t prop = sub - SUB_TO_PROP;
    const int composed = node != root;
    const uint32_t scratch_quat = scratch, scratch_matrix = scratch + 0x10u;
    uint32_t m = root + NODE_MATRIX;
    if (composed) {
        guest_call(FN_MATRIX_MULTIPLY_VA, scratch_matrix, node + NODE_MATRIX,
                   1, (const uint32_t[1]){ root + NODE_MATRIX });
        m = scratch_matrix;
    }

    guest_thiscall(vfunc(transform, VT_SET_POSITION), transform, 2,
                   (const uint32_t[2]){ m + MATRIX_TRANSLATION, 1u });
    const float scale = row0_length(m, composed);
    guest_thiscall(vfunc(prop, VT_SET_SCALE), prop, 1, (const uint32_t[1]){ bitsf(scale) });
    guest_call(FN_MAT3_TO_QUAT_VA, scratch_quat, m, 0, NULL);
    guest_thiscall(vfunc(transform, VT_SET_ROTATION), transform, 2,
                   (const uint32_t[2]){ scratch_quat, 1u });
}

/* The original keeps its temporaries (a quaternion, a matrix) in a 16-byte-aligned
 * frame of its own; the glue opens the same kind of frame below the caller's stack
 * and hands it in as `scratch`, so the calls made from it push below it. */
void attach_glue_follow_node(void)
{
    const uint32_t saved_esp = g_esp;
    g_esp = (g_esp - 0x60u) & ~0xFu;
    const uint32_t scratch = g_esp;
    attach_follow_node(g_ecx, GUEST_U32(saved_esp + 4u), GUEST_U32(saved_esp + 8u), scratch);
    g_esp = saved_esp;
    guest_return(8);
}

/*
 * What 0x001095C0 writes: the prop instance's transform block, through the three
 * setters - when they are the ones the prop classes install. Any other target is not
 * known here, so such a call runs as the original only.
 */
int attach_writes_follow_node(GuestRange *out, int max)
{
    const uint32_t sub = g_ecx;
    const uint32_t transform = sub + SUB_TO_TRANSFORM, prop = sub - SUB_TO_PROP;
    if (vfunc(transform, VT_SET_POSITION) != SETTER_POSITION_VA
        || vfunc(transform, VT_SET_ROTATION) != SETTER_ROTATION_VA
        || vfunc(prop, VT_SET_SCALE) != SETTER_SCALE_VA)
        return -1;
    /* both setters reach the instance through their own object: the transform's
     * +0x10 and the prop's +0x28 must name the same one */
    const uint32_t instance = GUEST_U32(prop + PROP_INSTANCE);
    if (GUEST_U32(transform + 0x10u) != instance)
        return -1;
    return add_write_range(out, max, 0, instance + INSTANCE_XFORM, INSTANCE_XFORM_BYTES);
}
