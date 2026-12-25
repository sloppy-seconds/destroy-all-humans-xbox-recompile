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
#include "types/heap.h"

#include <stddef.h>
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

/* ------------------------------------------------ the list's second switch */

/* A character's or prop's attachment list (object +0x68, built by 0x0010E150):
 * a ring of links to attachment sub-objects, and two switches that are passed on
 * to all of them. */
typedef struct {
    uint32_t next;               /* +0x00  AttachmentLink * (the ring's head is itself a link) */
    uint32_t prev;               /* +0x04 */
    uint32_t node[2];            /* +0x08  the node it hangs from: name, record */
    uint32_t attachment;         /* +0x10  AttachmentSub * */
} AttachmentLink;
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t first;              /* +0x08  AttachmentLink *: the ring's head starts here */
    uint8_t  unknown_0x0C[0x0C];
    uint8_t  switch_0x18;        /* +0x18 */
    uint8_t  shown;              /* +0x19 */
} AttachmentList;
typedef struct { uint32_t vtable; } AttachmentSub;
typedef struct {
    uint32_t set_switch_0x18;    /* +0x00 */
    uint32_t set_shown;          /* +0x04 */
} AttachmentVtable;
_Static_assert(offsetof(AttachmentLink, attachment) == 0x10, "AttachmentLink layout");
_Static_assert(offsetof(AttachmentList, first) == 0x08, "AttachmentList layout");
_Static_assert(offsetof(AttachmentList, shown) == 0x19, "AttachmentList layout");
_Static_assert(offsetof(AttachmentVtable, set_shown) == 0x04, "AttachmentVtable layout");

/* 0x0010DFE0. Turn everything that hangs on this object on or off: nothing to do
 * when the list already has that setting, else remember it and tell each
 * attachment (which passes it to its own list and its node, 0x00109710). `shown`
 * is handed on whole although only its low byte is the setting (kept). */
static void attachments_set_shown(AttachmentList *list, uint32_t list_va, uint32_t shown)
{
    if (list->shown == (uint8_t)shown)
        return;
    list->shown = (uint8_t)shown;
    uint32_t head = list_va + (uint32_t)offsetof(AttachmentList, first);
    for (uint32_t link = list->first; link != head; link = GUEST(const AttachmentLink, link)->next) {
        uint32_t sub = GUEST(const AttachmentLink, link)->attachment;
        uint32_t vtable = GUEST(const AttachmentSub, sub)->vtable;
        guest_thiscall(GUEST(const AttachmentVtable, vtable)->set_shown, sub, 1, &shown);
    }
}

/* thiscall, one argument popped; three saved registers. No result: every caller
 * overwrites the result register, which the original leaves path-dependent. */
void attach_glue_attachments_set_shown(void)
{
    uint32_t entry = g_esp, shown = guest_arg(0);
    g_esp = entry - 12u;
    attachments_set_shown(GUEST(AttachmentList, g_ecx), g_ecx, shown);
    g_esp = entry;
    guest_return(4);
}

/* The set_shown methods of the classes that are ever put on such a list (the
 * arguments of 0x0010E1B0's eleven call sites, and the vtables their constructors
 * store): */
#define SHOWN_PROP_VA      0x00109710u   /* props and characters: own list, then own node */
#define SHOWN_ACTOR_A_VA   0x00081790u   /* a flag byte, then as a prop */
#define SHOWN_ACTOR_B_VA   0x00041540u   /* a flag byte, then as a prop */
#define SHOWN_FORWARD_VA   0x0010EAC0u   /* hands it to the prop it belongs to */
#define SHOWN_IGNORE_VA    0x000C7E80u   /* does nothing */
#define ACTOR_A_FLAG       0x131u
#define ACTOR_B_FLAG       0x122u
#define SUB_TO_LIST        0x54u         /* attachment sub-object -> the prop's own list */
#define SUB_TO_NODE_HOLDER 0x14u         /* attachment sub-object -> the prop's instance */
#define NODE_FLAGS         0x2Cu         /* what 0x00108000 changes in the instance's node */
#define FORWARD_TO_PROP    0x04u         /* forwarding sub-object -> its prop */

static int list_shown_writes(GuestRange *out, int max, int n, uint32_t list_va);

/* what one attachment's set_shown may write */
static int sub_shown_writes(GuestRange *out, int max, int n, uint32_t sub)
{
    uint32_t method = vfunc(sub, (uint32_t)offsetof(AttachmentVtable, set_shown));
    if (method == SHOWN_IGNORE_VA)
        return n;
    if (method == SHOWN_FORWARD_VA) {
        sub = GUEST_U32(sub + FORWARD_TO_PROP) + SUB_TO_PROP;
        method = vfunc(sub, (uint32_t)offsetof(AttachmentVtable, set_shown));
    }
    if (method == SHOWN_ACTOR_A_VA)
        n = add_write_range(out, max, n, sub + ACTOR_A_FLAG, 1u);
    else if (method == SHOWN_ACTOR_B_VA)
        n = add_write_range(out, max, n, sub + ACTOR_B_FLAG, 1u);
    else if (method != SHOWN_PROP_VA)
        return -1;                       /* no class on these lists has another */
    n = add_write_range(out, max, n, GUEST_U32(GUEST_U32(sub + SUB_TO_NODE_HOLDER)) + NODE_FLAGS, 4u);
    return n < 0 ? -1 : list_shown_writes(out, max, n, sub + SUB_TO_LIST);
}

/* the list's switch and, link by link, whatever its attachments write. A list below
 * the first is walked whatever its setting is, which can only declare too much.
 * Each level adds a range, so the harness's limit ends the walk. */
static int list_shown_writes(GuestRange *out, int max, int n, uint32_t list_va)
{
    const AttachmentList *list = GUEST(const AttachmentList, list_va);
    uint32_t head = list_va + (uint32_t)offsetof(AttachmentList, first);
    n = add_write_range(out, max, n, list_va + (uint32_t)offsetof(AttachmentList, shown), 1u);
    for (uint32_t link = list->first; n >= 0 && link != head; link = GUEST(const AttachmentLink, link)->next)
        n = sub_shown_writes(out, max, n, GUEST(const AttachmentLink, link)->attachment);
    return n;
}

int attach_writes_attachments_set_shown(GuestRange *out, int max)
{
    if (GUEST(const AttachmentList, g_ecx)->shown == (uint8_t)guest_arg(0))
        return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AttachmentList, shown), 1u);
    return list_shown_writes(out, max, 0, g_ecx);
}

/* 0x00109710. Show or hide a prop or character, as the thing hanging on a list or on its own:
 * pass the setting to everything that hangs on it (0x0010DFE0), then to its instance's
 * node (0x00108000). `shown` is handed on whole although only its low byte counts (kept). */
#define ATTACHMENTS_SET_SHOWN_VA 0x0010DFE0u
#define INSTANCE_SET_SHOWN_VA    0x00108000u

typedef struct {
    uint8_t        unknown_0x00[0x14];
    uint32_t       instance;     /* +0x14  its first word is the root node record */
    uint8_t        unknown_0x18[0x3C];
    AttachmentList list;         /* +0x54  what hangs on this one */
} PropSub;
_Static_assert(offsetof(PropSub, instance) == SUB_TO_NODE_HOLDER, "PropSub layout");
_Static_assert(offsetof(PropSub, list) == SUB_TO_LIST, "PropSub layout");

static void prop_set_shown(uint32_t sub_va, uint32_t shown)
{
    guest_thiscall(ATTACHMENTS_SET_SHOWN_VA, sub_va + (uint32_t)offsetof(PropSub, list), 1, &shown);
    guest_thiscall(INSTANCE_SET_SHOWN_VA, GUEST(const PropSub, sub_va)->instance, 1, &shown);
}

/* thiscall, one argument popped; two saved registers. No result: no caller reads one, and
 * part of what the original leaves is the list walk's residue. */
void attach_glue_prop_set_shown(void)
{
    uint32_t entry = g_esp, shown = guest_arg(0);
    g_esp = entry - 8u;
    prop_set_shown(g_ecx, shown);
    g_esp = entry;
    guest_return(4);
}

/* The node's flags, always, then the list's switch and, when it changes, everything below. */
int attach_writes_prop_set_shown(GuestRange *out, int max)
{
    const PropSub *sub = GUEST(const PropSub, g_ecx);
    uint32_t list_va = g_ecx + (uint32_t)offsetof(PropSub, list);
    int n = add_write_range(out, max, 0, GUEST_U32(sub->instance) + NODE_FLAGS, 4u);
    if (sub->list.shown == (uint8_t)guest_arg(0))
        return add_write_range(out, max, n, list_va + (uint32_t)offsetof(AttachmentList, shown), 1u);
    return list_shown_writes(out, max, n, list_va);
}

/* 0x0010E080. Let go of everything that hangs on an object: unlink and free every link of its
 * attachment list. The attachments themselves are left alone. Returns the address of the
 * list's ring, which is where the walk ends. */
typedef struct {
    uint32_t next;               /* +0x00  AttachmentLink * */
    uint32_t prev;               /* +0x04 */
    uint32_t count;              /* +0x08 */
} AttachmentRing;

static uint32_t attachments_clear(uint32_t list_va)
{
    uint32_t ring_va = list_va + (uint32_t)offsetof(AttachmentList, first);
    AttachmentRing *ring = GUEST(AttachmentRing, ring_va);
    uint32_t link_va = ring->next;
    while (link_va != ring_va) {
        AttachmentLink *link = GUEST(AttachmentLink, link_va);
        uint32_t next = link->next, prev = link->prev;
        GUEST(AttachmentLink, prev)->next = next;
        GUEST(AttachmentLink, next)->prev = prev;
        link->next = 0;
        link->prev = 0;
        game_free(link_va);
        ring->count--;
        link_va = next;
    }
    return ring_va;
}

/* thiscall; plain ret; the result is the ring's address on both paths */
void attach_glue_attachments_clear(void)
{
    g_eax = attachments_clear(g_ecx);
    guest_return(0);
}

/* The ring, every link's two pointers, and the frees of all the links worked out together
 * (memory_free_many_writes). A list longer than ATTACHMENTS_MAX gives -1. */
#define ATTACHMENTS_MAX 128
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);

int attach_writes_attachments_clear(GuestRange *out, int max)
{
    uint32_t ring_va = g_ecx + (uint32_t)offsetof(AttachmentList, first), links[ATTACHMENTS_MAX];
    int n = add_write_range(out, max, 0, ring_va, (uint32_t)sizeof(AttachmentRing)), count = 0;
    for (uint32_t va = GUEST(const AttachmentRing, ring_va)->next; va != ring_va;
         va = GUEST(const AttachmentLink, va)->next) {
        if (count == ATTACHMENTS_MAX)
            return -1;
        links[count++] = va;
        n = add_write_range(out, max, n, va, (uint32_t)offsetof(AttachmentLink, node));
    }
    return count ? memory_free_many_writes(out, max, n, links, count) : n;
}

/* ------------------------------------------------ the walks over the list */

/* An attachment's methods that the two walks below use. */
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t follow_look;        /* +0x08  (the parent instance's transform block's field) */
    uint32_t follow_node;        /* +0x0C  (parent instance, node record) */
    uint32_t options;            /* +0x10  () -> ATTACHMENT_OWN_LOOK */
    uint32_t unknown_0x14;
    uint32_t message_target;     /* +0x18  () -> the object that takes messages, or 0 */
} AttachmentWalkVtable;
_Static_assert(offsetof(AttachmentWalkVtable, options) == 0x10, "AttachmentWalkVtable layout");
_Static_assert(offsetof(AttachmentWalkVtable, message_target) == 0x18, "AttachmentWalkVtable layout");
#define ATTACHMENT_OWN_LOOK 4u   /* it does not take over the parent's */

/* The list seen from the walks: the instance everything hangs from. */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t first;              /* +0x08  AttachmentLink *: the ring's head */
    uint8_t  unknown_0x0C[0x08];
    uint32_t parent;             /* +0x14  ParentInstance * */
} AttachmentWalkList;
typedef struct { uint32_t root; } ParentInstance;                             /* a node, 0 before it is built */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t state; } ParentRoot;     /* +0x1C */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t look; } ParentState;     /* +0x2C */
typedef struct { uint8_t unknown_0x00[8]; uint32_t message; } MessageTargetVtable;   /* +0x08 */
_Static_assert(offsetof(AttachmentWalkList, first) == offsetof(AttachmentList, first), "AttachmentWalkList layout");
_Static_assert(offsetof(AttachmentWalkList, parent) == 0x14, "AttachmentWalkList layout");
_Static_assert(offsetof(ParentRoot, state) == 0x1C, "ParentRoot layout");
_Static_assert(offsetof(ParentState, look) == 0x2C, "ParentState layout");

static const AttachmentWalkVtable *attachment_methods(uint32_t sub)
{
    return GUEST(const AttachmentWalkVtable, GUEST(const AttachmentSub, sub)->vtable);
}

/* 0x0010E0C0. Once a frame: bring everything that hangs on an object along with it. Nothing
 * to do while the parent instance has no root node. An attachment that does not keep a look
 * of its own is first given the parent's; then each follows its node. The parent, the
 * attachment and the next link are read again after every call. */
static void attachments_follow(uint32_t list_va)
{
    const AttachmentWalkList *list = GUEST(const AttachmentWalkList, list_va);
    const uint32_t head = list_va + (uint32_t)offsetof(AttachmentWalkList, first);
    if (GUEST(const ParentInstance, list->parent)->root == 0)
        return;
    for (uint32_t link_va = list->first; link_va != head;) {
        const AttachmentLink *link = GUEST(const AttachmentLink, link_va);
        const uint32_t asked = link->attachment;
        if (!(guest_thiscall(attachment_methods(asked)->options, asked, 0, NULL) & ATTACHMENT_OWN_LOOK)) {
            const uint32_t root = GUEST(const ParentInstance, list->parent)->root;
            const uint32_t look = GUEST(const ParentState, GUEST(const ParentRoot, root)->state)->look;
            const uint32_t sub = link->attachment;
            guest_thiscall(attachment_methods(sub)->follow_look, sub, 1, &look);
        }
        const uint32_t sub = link->attachment;
        const uint32_t where[2] = { list->parent, link->node[1] };
        guest_thiscall(attachment_methods(sub)->follow_node, sub, 2, where);
        link_va = link->next;
    }
}

/* thiscall, plain ret, three saved registers; eax is residue and no caller reads it */
void attach_glue_attachments_follow(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    attachments_follow(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0010E110. Pass a message on to everything that hangs on an object. An attachment names
 * the object that takes its messages, or none. The next link is read before the message is
 * delivered, so an attachment may leave the list on hearing it. */
static void attachments_message(uint32_t list_va, uint32_t message)
{
    const uint32_t head = list_va + (uint32_t)offsetof(AttachmentWalkList, first);
    for (uint32_t link_va = GUEST(const AttachmentWalkList, list_va)->first; link_va != head;) {
        const AttachmentLink *link = GUEST(const AttachmentLink, link_va);
        const uint32_t target = guest_thiscall(attachment_methods(link->attachment)->message_target,
                                               link->attachment, 0, NULL);
        link_va = link->next;
        if (target)
            guest_thiscall(GUEST(const MessageTargetVtable, GUEST(const AttachmentSub, target)->vtable)->message,
                           target, 1, &message);
    }
}

/* thiscall, one argument, ret 4, three saved registers; no result */
void attach_glue_attachments_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 12u;
    attachments_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* Both walks end in other objects' virtual functions, which write whatever they write:
 * checked with DAH_READABLE=trace, never by running them twice. */
int attach_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000A2B70: an attachment follows its node (slot +0x0C of the vtable 0x0022FBF0): exactly the
 * routine above, 0x001095C0, which other classes have in that slot. */
#define ATTACHMENT_FOLLOW_NODE_VA 0x001095C0u   /* thiscall (sub-object), (parent, node) */

static void attachment_follow_plainly(uint32_t sub_va, uint32_t parent, uint32_t node)
{
    const uint32_t where[2] = { parent, node };
    guest_thiscall(ATTACHMENT_FOLLOW_NODE_VA, sub_va, 2, where);
}

/* thiscall, two arguments, ret 8: a tail jump, so the target sees the same arguments; no result.
 * It writes what the target does (attach_writes_follow_node). */
void attach_glue_follow_plainly(void)
{
    attachment_follow_plainly(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x00086150: an attachment with a physics body of its own follows its node, then its body is
 * put where the object now is: position first, orientation after it. Slot +0x0C of the vtable
 * 0x0022DFBC. */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t place_vtable;       /* +0x04  the object's placement part starts here */
    uint8_t  unknown_0x08[0xA4];
    uint32_t body_vtable;        /* +0xAC  the part that owns the body starts here */
} AttachmentWithBody;
typedef struct { uint32_t position, orientation; } AttachedPlaceVtable;                 /* +0x00, +0x04: () -> address */
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t set_position;       /* +0x48: (position, 0) */
    uint32_t unknown_0x4C;
    uint32_t set_orientation;    /* +0x50: (orientation, 0) */
} AttachedBodyVtable;
_Static_assert(offsetof(AttachmentWithBody, body_vtable) == 0xAC, "AttachmentWithBody layout");
_Static_assert(offsetof(AttachedBodyVtable, set_position) == 0x48, "AttachedBodyVtable layout");
_Static_assert(offsetof(AttachedBodyVtable, set_orientation) == 0x50, "AttachedBodyVtable layout");

static void attachment_follow_with_body(uint32_t sub_va, uint32_t parent, uint32_t node)
{
    const AttachmentWithBody *sub = GUEST(const AttachmentWithBody, sub_va);
    const uint32_t place = sub_va + (uint32_t)offsetof(AttachmentWithBody, place_vtable);
    const uint32_t body = sub_va + (uint32_t)offsetof(AttachmentWithBody, body_vtable);
    uint32_t to[2] = { 0, 0 };
    attachment_follow_plainly(sub_va, parent, node);
    to[0] = guest_thiscall(GUEST(const AttachedPlaceVtable, sub->place_vtable)->position, place, 0, NULL);
    guest_thiscall(GUEST(const AttachedBodyVtable, sub->body_vtable)->set_position, body, 2, to);
    to[0] = guest_thiscall(GUEST(const AttachedPlaceVtable, sub->place_vtable)->orientation, place, 0, NULL);
    guest_thiscall(GUEST(const AttachedBodyVtable, sub->body_vtable)->set_orientation, body, 2, to);
}

/* thiscall, two arguments, ret 8, three saved registers; no result. The original reads the body's
 * vtable before it asks for the place (a getter), and has pushed the second argument by then. */
void attach_glue_follow_with_body(void)
{
    const uint32_t entry = g_esp, parent = guest_arg(0), node = guest_arg(1);
    g_esp = entry - 12u;
    attachment_follow_with_body(g_ecx, parent, node);
    g_esp = entry;
    guest_return(8);
}

/* 0x00081760: show or hide an attachment. The wish is remembered; while something holds the
 * attachment hidden, hiding is all that happens (0x00109CD0, not readable yet). */
#define ATTACHMENT_SHOW_VA 0x00109CD0u   /* thiscall (whether) */
typedef struct { uint8_t unknown_0x000[0x12F]; uint8_t held_hidden, wanted_shown; } ShownAttachment;   /* +0x12F, +0x130 */
_Static_assert(offsetof(ShownAttachment, held_hidden) == 0x12F, "ShownAttachment layout");

static void attachment_show(uint32_t attachment_va, uint32_t *argument)
{
    ShownAttachment *attachment = GUEST(ShownAttachment, attachment_va);
    attachment->wanted_shown = (uint8_t)*argument;
    if (attachment->held_hidden)
        *argument = 0;
    guest_thiscall(ATTACHMENT_SHOW_VA, attachment_va, 1, argument);
}

/* thiscall, one argument of which the low byte counts, ret 4: a tail jump on the reused argument
 * slot; no result */
void attach_glue_attachment_show(void)
{
    attachment_show(g_ecx, GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}
