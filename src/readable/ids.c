/*
 * Id tests and classification.
 *
 * Readable versions of retail routines, shadow-verified against the lifted
 * code (see docs/readable-c-plan.md). Each routine: a readable function on
 * typed structs, a glue that moves arguments and register residue, and the
 * list of guest memory it may write.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/nodes.h"
#include "types/objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>
#include "types/lists.h"
#include "types/arrays.h"
#include "types/records.h"
#include "types/handles.h"
#include "types/memory.h"
#include "types/vertex.h"
#include "types/ids.h"


/* 0x0009A230: is the id (argument) one of five? The answer is written to al
 * only (`mov al, 1` / `sete al`), so the rest of eax is the id's. */
static int is_one_of_five_ids(uint32_t id)
{
    return id == 0x71C8DF8Fu || id == 0x9D4EA2E9u || id == 0x1DE7E3DAu
        || id == 0x3BE6820Cu || id == 0xA75FFAEBu;
}

void ids_glue_is_one_of_five_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | (uint32_t)is_one_of_five_ids(id);
    guest_return(4);
}

/* Is the id a class's own, or one of the three ids of the classes it shares with 0x0009A230's
 * (0x1DE7E3DA, 0x3BE6820C, 0xA75FFAEB)? A method of four classes, reached through their
 * tables; they differ in the class's own id only. */
static bool is_own_or_shared_id(uint32_t id, uint32_t own_id)
{
    return id == own_id || id == 0x1DE7E3DAu || id == 0x3BE6820Cu || id == 0xA75FFAEBu;
}

static bool class_d995479a_is(uint32_t id) { return is_own_or_shared_id(id, 0xD995479Au); }   /* 0x0009A8C0 */
static bool class_b0011e79_is(uint32_t id) { return is_own_or_shared_id(id, 0xB0011E79u); }   /* 0x000A2140 */
static bool class_e05ff757_is(uint32_t id) { return is_own_or_shared_id(id, 0xE05FF757u); }   /* 0x000A4E60 */
static bool class_448598fe_is(uint32_t id) { return is_own_or_shared_id(id, 0x448598FEu); }   /* 0x000A8540 */

/* one argument (the id); ret 4; the answer is in al, over the id */
void ids_glue_class_d995479a_is(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | class_d995479a_is(id);
    guest_return(4);
}

void ids_glue_class_b0011e79_is(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | class_b0011e79_is(id);
    guest_return(4);
}

void ids_glue_class_e05ff757_is(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | class_e05ff757_is(id);
    guest_return(4);
}

void ids_glue_class_448598fe_is(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | class_448598fe_is(id);
    guest_return(4);
}

/* Objects whose kind is the id of the object at +0xD8. */
typedef struct { uint8_t unknown_0x00[0xD8]; uint32_t kind; } KindD8;     /* +0xD8: IdObject * */
_Static_assert(offsetof(KindD8, kind) == 0xD8, "KindD8 layout");

static uint32_t kind_d8(const KindD8 *o) { return GUEST(const IdObject, o->kind)->id; }

/* 0x0004F710: is the kind 0x279E961B or 0x65E86346? */
static bool kind_d8_is_one_of_two(const KindD8 *o)
{
    uint32_t id = kind_d8(o);
    return id == 0x279E961Bu || id == 0x65E86346u;
}

void ids_glue_kind_d8_is_one_of_two(void) { g_eax = kind_d8_is_one_of_two(GUEST(KindD8, g_ecx)); guest_return(0); }

/* 0x0004F6F0: is the kind anything but 0xF1BE7E52? */
static bool kind_d8_is_not_f1be7e52(const KindD8 *o) { return kind_d8(o) != 0xF1BE7E52u; }

void ids_glue_kind_d8_is_not_f1be7e52(void)
{
    const KindD8 *o = GUEST(KindD8, g_ecx);
    bool ne = kind_d8_is_not_f1be7e52(o);
    g_eax = (o->kind & ~0xFFu) | ne;     /* answer in al over the object pointer */
    g_ecx = ne;                          /* residue */
    guest_return(0);
}

/* 0x0009C330 (an ability's vtable +0xA4): the id of the state its state machine is in
 * (the record at +0xD8). */
static uint32_t current_state_id(const KindD8 *o) { return kind_d8(o); }

void ids_glue_current_state_id(void)
{
    g_eax = current_state_id(GUEST(const KindD8, g_ecx));
    guest_return(0);
}

/* 0x00013D30: is the id one of six? Answer in al only; the rest of eax is
 * the id's. */
static bool is_one_of_six_ids(uint32_t id)
{
    return id == 0x5A5313A0u || id == 0x1975BCEDu || id == 0xB405C7B6u
        || id == 0x883240FCu || id == 0x38082939u || id == 0xA75FFAEBu;
}

void ids_glue_is_one_of_six_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_one_of_six_ids(id);
    guest_return(4);
}

/* 0x00052010: is the id 0xF149B6B8 or 0x55546BF7? al only. */
static bool is_one_of_two_ids(uint32_t id) { return id == 0xF149B6B8u || id == 0x55546BF7u; }

void ids_glue_is_one_of_two_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_one_of_two_ids(id);
    guest_return(4);
}

/* 0x0004F4E0: is the id 0x38082939 or 0xA75FFAEB? al only. */
static bool is_38082939_or_a75ffaeb(uint32_t id) { return id == 0x38082939u || id == 0xA75FFAEBu; }

void ids_glue_is_38082939_or_a75ffaeb(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_38082939_or_a75ffaeb(id);
    guest_return(4);
}

/* 0x0004C990: false when the object at +0x90 exists and has the id
 * 0x48C1B938, else true. */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t other; } Other90;            /* +0x90: IdObject * */
_Static_assert(offsetof(Other90, other) == 0x90, "Other90 layout");

static bool not_kind_90_48c1b938(const Other90 *o)
{
    return !(o->other && GUEST(const IdObject, o->other)->id == 0x48C1B938u);
}

void ids_glue_not_kind_90_48c1b938(void)
{
    g_eax = g_ecx = not_kind_90_48c1b938(GUEST(Other90, g_ecx));
    guest_return(0);
}

/* 0x001115C0: a checked downcast: the object itself if its type id is
 * 0xF4934FF7, else 0 (also 0 for null). */
#define TYPE_F4934FF7 0xF4934FF7u

typedef struct { uint32_t vtable; uint32_t type_id; } TypedObject;                 /* +0x04 */

static uint32_t as_type_f4934ff7(uint32_t obj)
{
    return obj && GUEST(const TypedObject, obj)->type_id == TYPE_F4934FF7 ? obj : 0u;
}

void ids_glue_as_type_f4934ff7(void) { g_eax = as_type_f4934ff7(g_ecx); guest_return(0); }

/* 0x00113FA0: classify an id: 0xE39A0696 -> 0; 0x069F112B, 0xFCDBD17E -> 2;
 * 0x777CAF31 -> 3; anything else -> 1. */
static uint32_t classify_id(uint32_t id)
{
    switch (id) {
    case 0xE39A0696u: return 0;
    case 0x069F112Bu:
    case 0xFCDBD17Eu: return 2;
    case 0x777CAF31u: return 3;
    default:          return 1;
    }
}

void ids_glue_classify_id(void) { g_eax = classify_id(guest_arg(0)); guest_return(8); }

/* 0x0002E9D0 */
void ids_glue_is_one_of_eight_ids(void)
{
    static const uint32_t ids[] = { 0x6B967D94u, 0x23E82F44u, 0x020AE7D2u, 0x09768C99u,
                                    0x3EAB94DEu, 0x7DAC3C5Au, 0x9F0255D3u, 0xF74BA7A2u };
    glue_id_in_set(ids, 8);
}
/* 0x0007DCD0: the bit for an id: 1 << i for the id at index i of the
 * eight-entry table at 0x0022C85C. Returns i, or 8 when it is not listed. */
#define ID_BIT_TABLE_VA 0x0022C85Cu

static uint32_t id_bit_index(uint32_t id)
{
    const uint32_t *table = GUEST(const uint32_t, ID_BIT_TABLE_VA);
    uint32_t i = 0;
    while (i < 8 && table[i] != id)
        i++;
    return i;
}

void ids_glue_id_bit_22c85c(void)
{
    uint32_t id = g_ecx, i = id_bit_index(id);
    g_eax = i < 8 ? 1u << i : id & ~0xFFu;   /* not listed: al = 0 over the id */
    guest_return(0);
}

/* 0x0006B730: recognise an id and fill in its handling: some ids set a
 * byte flag (one also stores a data address), two store a handler address
 * in the same place instead, and one only answers yes. Returns whether the
 * id was recognised. */
#define RECOGNISED_DATA_22B508   0x0022B508u
#define RECOGNISED_HANDLER_119500 0x00119500u
#define RECOGNISED_DATA_22B4FC   0x0022B4FCu

typedef struct {
    uint32_t id;
    union { uint8_t flag; uint32_t handler; } how;   /* +0x04 */
    uint32_t data;               /* +0x08 */
} Recognised;
_Static_assert(offsetof(Recognised, data) == 0x08, "Recognised layout");

static bool recognise_id_6b730(Recognised *r)
{
    switch (r->id) {
    case 0x9856C1D2u:
    case 0x17539B2Au:
    case 0x984D8FD9u:
        r->how.flag = 1;
        return true;
    case 0x3146F268u:
        r->how.flag = 1;
        r->data = RECOGNISED_DATA_22B508;
        return true;
    case 0xD35A7FDCu:
        return true;
    case 0xE6696813u:
        r->how.handler = RECOGNISED_HANDLER_119500;
        return true;
    case 0xF41C19CDu:
        r->how.handler = RECOGNISED_DATA_22B4FC;
        return true;
    default:
        return false;
    }
}

void ids_glue_recognise_id_6b730(void)
{
    Recognised *r = GUEST(Recognised, g_ecx);
    bool hit = recognise_id_6b730(r);
    g_eax = (r->id & ~0xFFu) | hit;
    guest_return(0);
}

int ids_writes_ecx_4_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 4u, 8); }

/* 0x00043370 */
void ids_glue_is_one_of_three_ids_b(void)
{
    static const uint32_t ids[] = { 0xAB958B2Cu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 3);
}

/* 0x0012C120 */
void ids_glue_is_b56127fa_or_ffee9e41(void)
{
    static const uint32_t ids[] = { 0xB56127FAu, 0xFFEE9E41u };
    glue_id_in_set(ids, 2);
}

/* 0x000889F0 */
void ids_glue_is_one_of_five_ids_c(void)
{
    static const uint32_t ids[] = { 0xCDEF6718u, 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}

/* 0x000A7420 */
void ids_glue_is_53cdbfe2_or_a75ffaeb(void)
{
    static const uint32_t ids[] = { 0x53CDBFE2u, 0xA75FFAEBu };
    glue_id_in_set(ids, 2);
}

/* 0x000621E0 */
void ids_glue_is_one_of_four_ids(void)
{
    static const uint32_t ids[] = { 0x92102CE7u, 0xB9AEDEAAu, 0x9537E8AFu, 0x1851F9D7u };
    glue_id_in_set(ids, 4);
}

/* 0x000154D0 */
void ids_glue_is_one_of_six_ids_b(void)
{
    static const uint32_t ids[] = { 0xF300C189u, 0x1975BCEDu, 0xB405C7B6u, 0x883240FCu,
                                    0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 6);
}

/* 0x000667E0 */
void ids_glue_is_one_of_three_ids(void)
{
    static const uint32_t ids[] = { 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 3);
}
/* 0x0006B7E0 */
void ids_glue_is_e60ee861_or_4bc2f208(void)
{
    static const uint32_t ids[] = { 0xE60EE861u, 0x4BC2F208u };
    glue_id_in_set(ids, 2);
}
/* 0x0008C370 */
void ids_glue_is_one_of_four_ids_b(void)
{
    static const uint32_t ids[] = { 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 4);
}

/* 0x000AB300 */
void ids_glue_is_one_of_four_ids_c(void)
{
    static const uint32_t ids[] = { 0x0634F863u, 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 4);
}

/* 0x00087F30 */
void ids_glue_is_one_of_five_ids_b(void)
{
    static const uint32_t ids[] = { 0x684CEB37u, 0xF6A6AE70u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}
/* 0x0008DC70 */
void ids_glue_is_ee6c29ec_or_55546bf7(void)
{
    static const uint32_t ids[] = { 0xEE6C29ECu, 0x55546BF7u };
    glue_id_in_set(ids, 2);
}

/* 0x000514A0: is an object the player, by the id its class checks accept? No for a null one. The player's
 * mover hands this routine to its base's constructor (0x000824D0) as a callback. */
#define PLAYER_CHECK_ID 0xF149B6B8u
typedef struct { uint32_t is_kind; } KindVtable;             /* +0x00  (id) -> al */

/* `argument`: the caller's own argument is not used; its slot carries the id to the method */
static uint32_t is_player_kind(uint32_t object, uint32_t *argument)
{
    *argument = PLAYER_CHECK_ID;
    return guest_thiscall(GUEST(const KindVtable, GUEST_U32(object))->is_kind, object, 1, argument);
}

/* thiscall, one argument, ret 4 (the method's own, by a tail jump). For a null object the result register
 * is the caller's; else the vtable is in it at the jump, and the method may leave its upper bytes. */
void ids_glue_is_player_kind(void)
{
    const uint32_t object = g_ecx;
    if (object) {
        g_eax = GUEST_U32(object);
        g_eax = is_player_kind(object, GUEST(uint32_t, g_esp + 4u));
    }
    guest_return(4);
}

/* the argument's slot; the classes' kind checks compare the id with constants and write nothing */
int ids_writes_is_player_kind(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}


/* 0x000A1250 (slot +0x1C of a vtable): is the id the class's own, or one its base class answers to (0x0009A020)? */
#define CLASS_6460CAB8_ID      0x6460CAB8u
#define CLASS_6460CAB8_BASE_VA 0x0009A020u   /* thiscall (id) -> al */

static uint32_t class_6460cab8_is(uint32_t object, uint32_t id)
{
    if (id == CLASS_6460CAB8_ID)
        return (id & ~0xFFu) | 1u;
    return guest_thiscall(CLASS_6460CAB8_BASE_VA, object, 1, &id);
}

/* one argument (the id); ret 4; the answer is in al. The original jumps to the base class's method. */
void ids_glue_class_6460cab8_is(void)
{
    g_eax = class_6460cab8_is(g_ecx, guest_arg(0));
    guest_return(4);
}
