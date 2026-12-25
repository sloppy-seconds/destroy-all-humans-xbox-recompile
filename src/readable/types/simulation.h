/* The physics simulation's own objects: a group of bodies that wake and sleep together (vtable
 * 0x0023207C), a body, and a constraint between two bodies. Only the fields the readable routines use
 * are named; memory.c (BodyGroup, WaitingGroup) and contact.c (SleepGroup) have further views of the
 * same group. */
#ifndef DAH_READABLE_TYPES_SIMULATION_H
#define DAH_READABLE_TYPES_SIMULATION_H

#include <stddef.h>
#include <stdint.h>

/* The top bit of a list's capacity says that the block is not the list's own. */
typedef struct { uint32_t block; int32_t count; uint32_t capacity; } SimulationList;
_Static_assert(sizeof(SimulationList) == 0x0C, "SimulationList layout");

typedef struct {
    uint32_t vtable;             /* +0x00  SimulationIslandVtable * */
    uint8_t  unknown_0x04[0x18];
    uint32_t pair_listener;      /* +0x1C  the vtable of the part that hears of pairs coming and going */
    uint8_t  unknown_0x20[8];
    uint8_t  changed;            /* +0x28  something left: the group may have come apart */
    uint8_t  unknown_0x29[0x13];
    SimulationList bodies;       /* +0x3C  SimulationBody *[] */
    uint8_t  unknown_0x48[4];
    SimulationList actions;      /* +0x4C  pointers */
    SimulationList constraints;  /* +0x58  SimulationConstraint *[] */
    uint8_t  unknown_0x64[4];
    SimulationList pairs;        /* +0x68  16 bytes each: the two things, their agent, a word */
    SimulationList waiting;      /* +0x74  8 bytes each: the two things of a pair not taken in yet */
    SimulationList pairs_0x80;   /* +0x80  8 bytes each: pairs found near a body (WaitingGroup) */
    SimulationList pairs_0x8C;   /* +0x8C  8 bytes each */
} SimulationIsland;
_Static_assert(offsetof(SimulationIsland, pair_listener) == 0x1C, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, changed) == 0x28, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, bodies) == 0x3C, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, actions) == 0x4C, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, constraints) == 0x58, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, pairs) == 0x68, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, waiting) == 0x74, "SimulationIsland layout");
_Static_assert(offsetof(SimulationIsland, pairs_0x8C) == 0x8C, "SimulationIsland layout");

typedef struct {
    uint32_t delete_self;        /* +0x00  (1: free it) */
    uint32_t constraint_left;    /* +0x04  (constraint) */
    uint32_t needs_add;          /* +0x08  (constraint, SolverNeeds *) */
    uint32_t needs_drop;         /* +0x0C  (constraint, SolverNeeds *) */
    uint32_t size_add;           /* +0x10  (bytes) */
} SimulationIslandVtable;
#define ISLAND_NEEDS_ADD_VA  0x000C3990u     /* the one class's methods: they write the group's sums */
#define ISLAND_NEEDS_DROP_VA 0x000C39E0u     /* at +0x08 .. +0x1B */
#define ISLAND_SUMS_OFFSET   0x08u
#define ISLAND_SUMS_BYTES    0x14u

/* What a constraint needs of the solver; the group keeps the sums. */
typedef struct { uint32_t word[4]; } SolverNeeds;

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint16_t bytes, uses;        /* +0x04, +0x06 */
    uint32_t listener;           /* +0x08  the vtable of the part that hears what happens to the bodies */
    uint32_t body[2];            /* +0x0C */
    uint32_t island;             /* +0x14  SimulationIsland *, 0 outside the world */
    uint32_t unknown_0x18;       /* +0x18 */
} SimulationConstraint;
_Static_assert(offsetof(SimulationConstraint, uses) == 0x06, "SimulationConstraint layout");
_Static_assert(offsetof(SimulationConstraint, body) == 0x0C, "SimulationConstraint layout");
_Static_assert(offsetof(SimulationConstraint, island) == 0x14, "SimulationConstraint layout");
_Static_assert(sizeof(SimulationConstraint) == 0x1C, "SimulationConstraint layout");

typedef struct {
    uint32_t delete_self;        /* +0x00  (1: free it) */
    uint8_t  unknown_0x04[0x24];
    uint32_t get_needs;          /* +0x28  (SolverNeeds *) */
} SimulationConstraintVtable;
_Static_assert(offsetof(SimulationConstraintVtable, get_needs) == 0x28, "SimulationConstraintVtable layout");

typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint8_t  fixed;              /* +0x40  not 0: in no group (GroupedBody.left_out) */
    uint8_t  unknown_0x41[3];
    uint32_t island;             /* +0x44  SimulationIsland * */
    uint8_t  unknown_0x48[0x10];
    uint32_t place;              /* +0x58  in the group's list of bodies */
    uint16_t contact_wait;       /* +0x5C  how many steps may pass between two messages about a contact */
    uint8_t  unknown_0x5E[2];
    uint32_t contact_listeners;  /* +0x60 */
    int32_t  contact_listener_count;                                          /* +0x64 */
} SimulationBody;
_Static_assert(offsetof(SimulationBody, island) == 0x44, "SimulationBody layout");
_Static_assert(offsetof(SimulationBody, place) == 0x58, "SimulationBody layout");
_Static_assert(offsetof(SimulationBody, contact_wait) == 0x5C, "SimulationBody layout");
_Static_assert(offsetof(SimulationBody, contact_listener_count) == 0x64, "SimulationBody layout");

#endif /* DAH_READABLE_TYPES_SIMULATION_H */
