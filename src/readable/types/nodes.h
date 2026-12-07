/*
 * The reference-counted node base several classes share: a vtable, a 16-bit
 * reference count at +0x06, and a parent at +0x0C whose count a new node
 * raises. Seen in the constructors at 0x000B8320 (vtable 0x00230F20) and
 * 0x00165160 (vtable 0x0023A35C, a transform node).
 */
#ifndef DAH_READABLE_TYPES_NODES_H
#define DAH_READABLE_TYPES_NODES_H

#include "../readable.h"

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint16_t unknown_0x04;
    uint16_t ref_count;          /* +0x06 */
    uint32_t field_0x08;         /* +0x08  cleared by the constructors */
    uint32_t parent;             /* +0x0C  NodeBase *, may be 0 */
} NodeBase;
_Static_assert(offsetof(NodeBase, ref_count) == 0x06, "NodeBase layout");
_Static_assert(offsetof(NodeBase, field_0x08) == 0x08, "NodeBase layout");
_Static_assert(offsetof(NodeBase, parent) == 0x0C, "NodeBase layout");

#endif
