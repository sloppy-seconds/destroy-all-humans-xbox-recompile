/*
 * Psychokinesis: routines that run every frame while it holds an object
 * (found by coverage on tools/routes/farm_pk_cows.txt). It is built as a
 * weapon class beside the alien weapon's (0xA5xxx next to 0xA8xxx), and its
 * beam is the same arc (weapons.c, anim.c).
 */
#include "readable.h"

#include <string.h>

/* ---------------------------------------------------------------- kinds */

/* 0x000A5600 (a vtable method): is this one of the class ids the object
 * answers to? Six ids. eax keeps the id's upper bytes, al the answer. */
static const uint32_t PK_KINDS[6] = {
    0xF762918Fu, 0x2B34A201u, 0x9D4EA2E9u, 0x1DE7E3DAu, 0x3BE6820Cu, 0xA75FFAEBu,
};

static int pk_is_kind(uint32_t id)
{
    for (int i = 0; i < 6; i++)
        if (id == PK_KINDS[i])
            return 1;
    return 0;
}

void abilities_glue_pk_is_kind(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & 0xFFFFFF00u) | (uint32_t)pk_is_kind(id);
    guest_return(4);
}

int abilities_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* The engine's checked casts: the object itself if its kind check (a vtable
 * method taking a class id, answering in al) accepts `id`, else 0; 0 stays
 * 0. They differ only in the id and in which vtable slot holds the check. */
static uint32_t cast_by_kind(uint32_t obj, uint32_t vt_off, uint32_t id)
{
    if (!obj)
        return 0;
    uint32_t yes = guest_call(GUEST_U32(GUEST_U32(obj) + vt_off), obj, g_edx, 1, &id) & 0xFFu;
    return yes ? obj : 0;
}

/* thiscall, plain ret, esi saved: one glue for every cast */
static void cast_glue(uint32_t vt_off, uint32_t id)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;                  /* esi saved */
    g_eax = cast_by_kind(g_ecx, vt_off, id);
    g_esp = entry;
    guest_return(0);
}

/* 0x0008C290: kind check at vtable +0 */
void abilities_glue_as_kind_b1401582(void) { cast_glue(0x00u, 0xB1401582u); }
/* 0x00015600, 0x00015620, 0x0004A350: kind check at vtable +0x1C (the arc
 * update's casts) */
void abilities_glue_as_kind_1975bced(void) { cast_glue(0x1Cu, 0x1975BCEDu); }
void abilities_glue_as_kind_54473a6e(void) { cast_glue(0x1Cu, 0x54473A6Eu); }
void abilities_glue_as_kind_6e347c52(void) { cast_glue(0x1Cu, 0x6E347C52u); }

/* ---------------------------------------------------------------- modes */

/* The flag both mode queries read. */
#define PK_FLAG_1C4(self) (*GUEST(const uint8_t, (self) + 0x1C4u))

/* 0x000A56C0: a yes/no per mode: no for 0 and below or above 3, yes for 3,
 * and for 1 and 2 yes while the flag at +0x1C4 is clear. Returns eax as the
 * original leaves it (the mode's upper bytes where only al is set). */
static uint32_t pk_mode_allows(uint32_t self, int32_t mode)
{
    if (mode <= 0 || mode > 3)
        return (uint32_t)mode & 0xFFFFFF00u;
    if (mode == 3)
        return ((uint32_t)mode & 0xFFFFFF00u) | 1u;
    return PK_FLAG_1C4(self) == 0;
}

void abilities_glue_pk_mode_allows(void)
{
    g_eax = pk_mode_allows(g_ecx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* 0x000A56F0: a count per mode: 1 for modes 1 and 2, for mode 3 one more
 * while the flag at +0x1C4 is clear, 0 otherwise. */
static uint32_t pk_mode_count(uint32_t self, int32_t mode)
{
    if (mode == 1 || mode == 2)
        return 1;
    if (mode == 3)
        return (PK_FLAG_1C4(self) == 0) + 1u;
    return 0;
}

void abilities_glue_pk_mode_count(void)
{
    g_eax = pk_mode_count(g_ecx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* ---------------------------------------------------------------- maths */

#define MINUS_ONE_VA 0x002262E8u
#define PLUS_ONE_VA  0x00225C28u

/* 0x0003F8D0: -1 for a negative number, else 1 (NaN too). */
static double sign_of(float x)
{
    if ((x87_compare(x, 0.0) & (X87_C0 | X87_C2)) == X87_C0)     /* x < 0 */
        return *GUEST(const float, MINUS_ONE_VA);
    return *GUEST(const float, PLUS_ONE_VA);
}

void abilities_glue_sign_of(void)
{
    double r = sign_of(*GUEST(float, g_esp + 4u));
    guest_return(4);
    guest_return_st0(r);
}

/* ---------------------------------------------------------------- steering */

/* The psychokinesis weapon, as far as the steering reads it. */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t owner_va;           /* +0x20 the character holding it */
    uint8_t  unknown_0x24[0x10];
    uint8_t  active;             /* +0x34 */
    uint8_t  unknown_0x35[0x17B];
    float    input_curved;       /* +0x1B0 an axis that goes through the response curve */
    float    input_direct;       /* +0x1B4 an axis used as it is */
    float    input_second;       /* +0x1B8 passed through to the second output */
} PkWeapon;
_Static_assert(offsetof(PkWeapon, active) == 0x34, "PkWeapon.active");
_Static_assert(offsetof(PkWeapon, input_curved) == 0x1B0, "PkWeapon.input_curved");
_Static_assert(offsetof(PkWeapon, input_second) == 0x1B8, "PkWeapon.input_second");

#define PK_LOOKUP_VA        0x000A6F60u   /* a handle table lookup */
#define AS_KIND_B1401582_VA 0x0008C290u
#define SCALAR_ABS_VA       0x000D41A0u
#define SIGN_OF_VA          0x0003F8D0u
#define PK_KIND_883240FC    0x883240FCu
#define PK_DIRECT_DEADZONE_VA 0x0022FF44u /* 0.0001 */
#define PK_CURVE_DEADZONE_VA  0x0024AC00u /* 0.2 */
#define PK_CURVE_GAIN_VA      0x0024ACA0u /* 1.25 */
#define PK_CURVE_SCALE_VA     0x0024ACA4u /* 10 */

/* The object being steered: through the owner's component at +0x138, its
 * +0x11C handle, then two vtable queries (+0x58 nonzero, +0x14 the object)
 * and a kind check (0x883240FC); the target is that object's +0x10C cast
 * to kind 0xB1401582. 0 when any step fails. Queries only. */
static uint32_t pk_steered_object(const PkWeapon *w)
{
    uint32_t handle = GUEST_U32(w->owner_va + 0x138u) + 0x11Cu;
    uint32_t obj = guest_call(PK_LOOKUP_VA, handle, g_edx, 0, NULL);
    if (!obj || !guest_call(GUEST_U32(GUEST_U32(obj) + 0x58u), obj, g_edx, 0, NULL))
        return 0;
    obj = guest_call(GUEST_U32(GUEST_U32(obj) + 0x14u), obj, g_edx, 0, NULL);
    if (!obj)
        return 0;
    uint32_t kind = PK_KIND_883240FC;
    if (!(guest_call(GUEST_U32(GUEST_U32(obj) + 0x1Cu), obj, g_edx, 1, &kind) & 0xFFu))
        return 0;
    return guest_call(AS_KIND_B1401582_VA, GUEST_U32(obj + 0x10Cu), g_edx, 0, NULL);
}

static double abs_via_guest(float v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    guest_call(SCALAR_ABS_VA, g_ecx, g_edx, 1, &bits);
    return guest_pop_st0();
}

/* 0x000A58A0: steer the held object from the inputs: its +0x3C gets the
 * direct axis when that is past a tiny dead zone, otherwise the curved axis
 * through a dead zone of 0.2 and a cubic response,
 *   sign(b) x ((|b| - 0.2) x 1.25)^3 x 10   (0 inside the dead zone);
 * its +0x40 gets the second input. `scratch` is the original's local (the
 * curve value, 0 until set); `frame` where its calls go out from. */
static void pk_steer(const PkWeapon *w, uint32_t scratch, uint32_t frame)
{
    if (!w->active)
        return;
    g_esp = frame;
    uint32_t target = pk_steered_object(w);
    if (!target)
        return;
    float *out = GUEST(float, target + 0x3Cu);
    GUEST_U32(scratch) = 0;
    g_esp = frame;
    if (!(x87_compare(abs_via_guest(w->input_direct), *GUEST(const float, PK_DIRECT_DEADZONE_VA)) & (X87_C0 | X87_C3))) {
        out[0] = w->input_direct;                                  /* |a| > dead zone */
        out[1] = w->input_second;
        return;
    }
    g_esp = frame;
    double b = abs_via_guest(w->input_curved);
    const float dz = *GUEST(const float, PK_CURVE_DEADZONE_VA);
    if (!(x87_compare(b, dz) & (X87_C0 | X87_C3))) {               /* |b| > dead zone */
        float v = (float)x87_mul(x87_sub(b, dz), *GUEST(const float, PK_CURVE_GAIN_VA));
        *GUEST(float, scratch) = v;
        uint32_t bits;
        memcpy(&bits, &w->input_curved, 4);
        g_esp = frame;
        guest_call(SIGN_OF_VA, g_ecx, g_edx, 1, &bits);
        double s = guest_pop_st0();
        double cube = x87_mul(x87_mul(v, v), v);
        out[0] = (float)x87_mul(x87_mul(s, cube), *GUEST(const float, PK_CURVE_SCALE_VA));
    } else {
        out[0] = *GUEST(float, scratch);                           /* 0 */
    }
    out[1] = w->input_second;
}

void abilities_glue_pk_steer(void)
{
    uint32_t entry = g_esp;
    /* frame: the scratch slot (push ecx) at entry-4, edi and esi saved */
    pk_steer(GUEST(const PkWeapon, g_ecx), entry - 4u, entry - 12u);
    g_esp = entry;
    guest_return(0);
}

int abilities_writes_pk_steer(GuestRange *out, int max)
{
    const PkWeapon *w = GUEST(const PkWeapon, g_ecx);
    if (!w->active)
        return 0;
    uint32_t target = pk_steered_object(w);
    return target ? add_write_range(out, max, 0, target + 0x3Cu, 8) : 0;
}

/* ---------------------------------------------------------------- queries */

/* 0x000112E0: the dword at +0x18 of what the object's vtable +0x110 method
 * returns (a sub-object query, then one field). */
void abilities_glue_sub_0x110_field_18(void)
{
    uint32_t obj = g_ecx;
    uint32_t sub = guest_call(GUEST_U32(GUEST_U32(obj) + 0x110u), obj, g_edx, 0, NULL);
    g_eax = GUEST_U32(sub + 0x18u);
    guest_return(0);
}

/* 0x000112F0: the value the character's behaviour is running with (a script value:
 * type word, then the value), which sits in its behaviour holder. The holder is
 * embedded in the character; the virtual getter returns its address. */
typedef struct { uint32_t vtable; } BehavingCharacter;
typedef struct { uint8_t unknown_0x00[0x110]; uint32_t behaviour_holder; } CharacterVtable110;   /* +0x110: () -> BehaviourHolder * */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t value[2]; } BehaviourHolder;               /* +0x20: type, value */
_Static_assert(offsetof(CharacterVtable110, behaviour_holder) == 0x110, "CharacterVtable110 layout");
_Static_assert(offsetof(BehaviourHolder, value) == 0x20, "BehaviourHolder layout");

static uint32_t behaviour_value(uint32_t character)
{
    uint32_t vtable = GUEST(const BehavingCharacter, character)->vtable;
    uint32_t holder = guest_thiscall(GUEST(const CharacterVtable110, vtable)->behaviour_holder,
                                     character, 0, NULL);
    return holder + (uint32_t)offsetof(BehaviourHolder, value);
}

/* thiscall, plain ret. Writes nothing: the six getters in the slot (0x00012740,
 * 0x00013D90, 0x00015440, 0x00015B00, 0x00016C10, 0x00017510) are each one `this +
 * constant`. The classes that hold something else there (0x0022C9F8, 0x0022D498,
 * 0x0022E5E0) have a method that pops an argument, which this call does not push. */
void abilities_glue_behaviour_value(void) { g_eax = behaviour_value(g_ecx); guest_return(0); }

/* 0x0007E570: ask this object's controller the question its method at vtable
 * +0x94 answers (this -> +0x130 -> +0x88 is the object asked). A tail jump: the
 * method's result is ours, and it takes no arguments. */
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t holder; } HasHolder130;        /* +0x130 */
typedef struct { uint8_t unknown_0x00[0x88]; uint32_t controller; } Holder88;         /* +0x88 */
typedef struct { uint32_t vtable; } VirtualObject;
typedef struct { uint8_t unknown_0x00[0x94]; uint32_t method; } Vtable94;             /* +0x94 */
_Static_assert(offsetof(HasHolder130, holder) == 0x130, "HasHolder130 layout");
_Static_assert(offsetof(Holder88, controller) == 0x88, "Holder88 layout");
_Static_assert(offsetof(Vtable94, method) == 0x94, "Vtable94 layout");

static uint32_t controller_query(const HasHolder130 *self)
{
    uint32_t controller = GUEST(const Holder88, self->holder)->controller;
    uint32_t vtable = GUEST(const VirtualObject, controller)->vtable;
    return guest_thiscall(GUEST(const Vtable94, vtable)->method, controller, 0, NULL);
}

void abilities_glue_controller_query(void)
{
    g_eax = controller_query(GUEST(const HasHolder130, g_ecx));
    guest_return(0);
}

/* 0x00051010: a checked cast like those above, to a rigid body: the object itself if its first
 * virtual method, asked with the id the rigid body classes accept, says yes; else 0. */
#define KIND_RIGID_BODY 0x7E1FE4E4u
typedef struct { uint32_t is_kind; } KindCheckVtable;   /* +0x00: (id) -> bool */

static uint32_t as_rigid_body(uint32_t object)
{
    const uint32_t kind = KIND_RIGID_BODY;
    if (!object)
        return 0;
    return (uint8_t)guest_thiscall(GUEST(const KindCheckVtable, GUEST_U32(object))->is_kind, object, 1, &kind) ? object : 0;
}

/* thiscall, plain ret, one saved register */
void abilities_glue_as_rigid_body(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_rigid_body(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00081A30, 0x00081A50: is there an object, and is it of this kind? The checked casts above,
 * asked as questions. */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } KindCheckVtable1C;     /* +0x1C: (id) -> bool */
_Static_assert(offsetof(KindCheckVtable1C, is_kind) == 0x1C, "KindCheckVtable1C layout");

static uint32_t object_is_of_kind(uint32_t object, uint32_t id)
{
    if (!object)
        return 0;
    const uint32_t yes = guest_thiscall(GUEST(const KindCheckVtable1C, GUEST_U32(object))->is_kind, object, 1, &id);
    return (uint8_t)yes != 0;
}
static uint32_t is_of_kind_684ceb37(uint32_t object) { return object_is_of_kind(object, 0x684CEB37u); }
static uint32_t is_of_kind_00679937(uint32_t object) { return object_is_of_kind(object, 0x00679937u); }

/* thiscall, plain ret, one saved register; the whole result word is 0 or 1 */
void abilities_glue_is_of_kind_684ceb37(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = is_of_kind_684ceb37(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_is_of_kind_00679937(void)   /* the same */
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = is_of_kind_00679937(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005C260, 0x00062530, 0x00053FB0, 0x00053FD0: four more of the engine's checked casts: the
 * object itself when it answers to the class id, else 0; and 0 stays 0. Their ids are B405C7B6
 * (what the third-person camera calls a lockable object), 9D4EA2E9 (one of psychokinesis' own
 * ids), F762918F (the ability the player's Move hands its first argument to) and 38082939 (the
 * mover that gets the stick). */
#define KIND_LOCKABLE_OBJECT 0xB405C7B6u
#define KIND_PK_ABILITY      0x9D4EA2E9u
#define KIND_STEERED_ABILITY 0xF762918Fu
#define KIND_STICK_MOVER     0x38082939u

static uint32_t object_as_kind(uint32_t object, uint32_t kind) { return object_is_of_kind(object, kind) ? object : 0; }
static uint32_t as_lockable_object(uint32_t object) { return object_as_kind(object, KIND_LOCKABLE_OBJECT); }
static uint32_t as_pk_ability(uint32_t object)      { return object_as_kind(object, KIND_PK_ABILITY); }
static uint32_t as_steered_ability(uint32_t object) { return object_as_kind(object, KIND_STEERED_ABILITY); }
static uint32_t as_stick_mover(uint32_t object)     { return object_as_kind(object, KIND_STICK_MOVER); }

/* thiscall, plain ret, one saved register, all four */
void abilities_glue_as_lockable_object(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_lockable_object(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_as_pk_ability(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_pk_ability(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_as_steered_ability(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_steered_ability(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_as_stick_mover(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_stick_mover(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00018BD0, 0x00018BF0, 0x0004DC90: the same cast to three more classes: the one a psychokinetic hold can
 * act on (883240FC), the one whose type holds the rate of its gauge (00679937, see 0x0009D2D0), and an ability
 * during which the camera is not pulled (71C8DF8F). */
#define KIND_ABILITY_71C8DF8F 0x71C8DF8Fu
#define KIND_WITH_GAUGE_RATE  0x00679937u

static uint32_t as_kind_883240fc(uint32_t object) { return object_as_kind(object, PK_KIND_883240FC); }
static uint32_t as_kind_00679937(uint32_t object) { return object_as_kind(object, KIND_WITH_GAUGE_RATE); }
static uint32_t as_kind_71c8df8f(uint32_t object) { return object_as_kind(object, KIND_ABILITY_71C8DF8F); }

/* thiscall, plain ret, one saved register, all three */
void abilities_glue_as_kind_883240fc(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_kind_883240fc(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_as_kind_00679937(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_kind_00679937(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void abilities_glue_as_kind_71c8df8f(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_kind_71c8df8f(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00019D40: hand an argument to slot +0x28 of a character's present state (0x000112E0). In all 59 state
 * classes that method is empty (0x000C7E80). */
#define CHARACTER_STATE_VA 0x000112E0u   /* thiscall () -> state */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t unused_0x28; } CharacterStateVtable28;
_Static_assert(offsetof(CharacterStateVtable28, unused_0x28) == 0x28, "CharacterStateVtable28 layout");

static uint32_t character_state_pass_28(uint32_t character, uint32_t value)
{
    const uint32_t state = guest_thiscall(CHARACTER_STATE_VA, character, 0, NULL);
    return guest_thiscall(GUEST(const CharacterStateVtable28, GUEST_U32(state))->unused_0x28, state, 1, &value);
}

/* thiscall, one argument, popped by the target of a tail jump: ret 4; what is left in eax is the state */
void abilities_glue_character_state_pass_28(void)
{
    g_eax = character_state_pass_28(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00061A90: the cast of as_rigid_body (the class check is the first virtual method) to a class
 * of the HUD, 92102CE7: the marker the HUD puts on the current target (0x00061B20). */
#define KIND_TARGET_RETICLE 0x92102CE7u

static uint32_t as_target_reticle(uint32_t object)
{
    const uint32_t kind = KIND_TARGET_RETICLE;
    if (!object)
        return 0;
    return (uint8_t)guest_thiscall(GUEST(const KindCheckVtable, GUEST_U32(object))->is_kind, object, 1, &kind) ? object : 0;
}

void abilities_glue_as_target_reticle(void)   /* thiscall, plain ret, one saved register */
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_target_reticle(g_ecx);
    g_esp = entry;
    guest_return(0);
}
