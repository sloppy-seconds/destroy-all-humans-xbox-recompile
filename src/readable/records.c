/*
 * The 0x248-byte record table and its handles.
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


/* The table of 0x248-byte records that *0x00258544 points to. Routines read
 * the record's tail (from +0x14C) three ways: as 12-byte entries with a
 * float first, as a dword at +0x17C, and as floats from +0x1F8 with a dirty
 * byte at +0x246. Until the layout is known the three views are kept as a
 * union. */
#define RECORD_248_TABLE 0x00258544u

typedef struct { float value; uint32_t unknown_0x04[2]; } Record248Entry;
typedef struct {
    uint32_t unknown_0x000[2];
    uint32_t field_0x08;                             /* +0x08 */
    uint8_t  unknown_0x00C[0x14C - 0x0C];
    union {                                          /* +0x14C */
        Record248Entry entry[21];
        struct { uint8_t pad[0x17C - 0x14C]; uint32_t field_0x17C; } at_17c;
        struct {
            uint8_t pad[0x1F8 - 0x14C];
            float   value[19];                       /* +0x1F8 */
            uint8_t pad2[2];
            uint8_t dirty;                           /* +0x246 */
            uint8_t pad3;
        } at_1f8;
    } tail;
} Record248;
_Static_assert(sizeof(Record248) == 0x248, "Record248 size");
_Static_assert(offsetof(Record248, field_0x08) == 0x08, "Record248 layout");
_Static_assert(offsetof(Record248, tail.entry) == 0x14C, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_17c.field_0x17C) == 0x17C, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_1f8.value) == 0x1F8, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_1f8.dirty) == 0x246, "Record248 layout");

static uint32_t record_248_table(void) { return GUEST_U32(RECORD_248_TABLE); }

/* 0x000FF250: the address of record `index` (ecx). */
static uint32_t record_248_address(uint32_t index)
{
    return record_248_table() + index * (uint32_t)sizeof(Record248);
}

void records_glue_record_248_at(void)
{
    g_eax = record_248_address(g_ecx);
    guest_return(0);
}

/* 0x000FF180: entry i's value in the Record248 whose index this holds (its
 * first dword). x87 result. */
static float record_248_entry_value(uint32_t index, uint32_t i)
{
    return GUEST(const Record248, record_248_address(index))->tail.entry[i].value;
}

void records_glue_record_248_float_14c(void)
{
    uint32_t i = guest_arg(0), index = GUEST_U32(g_ecx);
    double v = record_248_entry_value(index, i);
    g_eax = i;
    g_edx = i * 3u;                      /* residue */
    guest_return(4);
    guest_return_st0(v);
}

/* A handle on a Record248: the record's index, and whether it is live. */
typedef struct {
    uint32_t index;              /* +0x00 */
    uint8_t  live;               /* +0x04 */
} Record248Handle;

/* 0x000FF1E0: when live, set float i of the record to v (copied as bits)
 * and mark the record dirty. Returns whether it was live. */
static bool record_248_set_float(const Record248Handle *h, uint32_t i, uint32_t v)
{
    Record248 *r;
    if (!h->live)
        return false;
    r = GUEST(Record248, record_248_address(h->index));
    memcpy(&r->tail.at_1f8.value[i], &v, 4);
    r->tail.at_1f8.dirty = 1;
    return true;
}

void records_glue_record_248_set_float(void)
{
    const Record248Handle *h = GUEST(Record248Handle, g_ecx);
    uint32_t i = guest_arg(0);
    if (!record_248_set_float(h, i, guest_arg(1))) {
        g_eax = g_eax & ~0xFFu;          /* al = 0 */
    } else {                             /* residue: word index, record offset, table */
        g_edx = h->index * 0x92u + i;
        g_ecx = h->index * (uint32_t)sizeof(Record248);
        g_eax = record_248_table();
    }
    guest_return(8);
}

int records_writes_record_248_set_float(GuestRange *out, int max)
{
    uint32_t table = GUEST_U32(RECORD_248_TABLE), idx = GUEST_U32(g_ecx);
    int n;
    if (!*GUEST(uint8_t, g_ecx + 4u))
        return 0;
    n = add_write_range(out, max, 0, table + (idx * 0x92u + guest_arg(0)) * 4u + 0x1F8u, 4);
    return add_write_range(out, max, n, table + idx * 0x248u + 0x246u, 1);
}

/* 0x000FF1A0: the dword at +0x17C of this one's Record248 (index at +0). */
static uint32_t record_248_field_17c(uint32_t index)
{
    return GUEST(const Record248, record_248_address(index))->tail.at_17c.field_0x17C;
}

void records_glue_record_248_field_17c(void)
{
    g_eax = record_248_field_17c(GUEST_U32(g_ecx));
    guest_return(0);
}

/* The head of a Record248 seen as rows: 20-byte rows from +0x10, a float
 * first. Another view of the same record. */
typedef struct { float value; uint32_t unknown_0x04[4]; } Record248Row;
typedef struct { uint8_t unknown_0x00[0x10]; Record248Row row[28]; } Record248Rows;
_Static_assert(sizeof(Record248Row) == 20, "Record248Row size");
_Static_assert(sizeof(Record248Rows) <= sizeof(Record248), "Record248Rows fits");

/* 0x000FF160: the value of row i of this one's record. ST0. */
static float record_248_float_10(uint32_t index, uint32_t i)
{
    return GUEST(const Record248Rows, record_248_address(index))->row[i].value;
}

void records_glue_record_248_float_10(void)
{
    uint32_t i = guest_arg(0), index = GUEST_U32(g_ecx);
    double r = record_248_float_10(index, i);
    g_eax = i;                           /* residue: i, i * 5, the record */
    g_edx = i * 5u;
    guest_return(4);
    guest_return_st0(r);
}

/* 0x000FF220: set the third word of row i of this one's record, a float. */
typedef struct { float value; uint32_t unknown_0x04; float third; uint32_t unknown_0x0C[2]; } Record248RowThird;
typedef struct { uint8_t unknown_0x00[0x10]; Record248RowThird row[28]; } Record248RowsThird;
_Static_assert(sizeof(Record248RowsThird) == sizeof(Record248Rows), "Record248RowsThird layout");
_Static_assert(offsetof(Record248RowsThird, row[0].third) == 0x18, "Record248RowsThird layout");

static void record_248_set_row_third(uint32_t index, uint32_t i, float value)
{
    GUEST(Record248RowsThird, record_248_address(index))->row[i].third = value;
}

/* thiscall (row, float); ret 8; eax is left holding the row number, which the one caller does not read */
void records_glue_record_248_set_row_third(void)
{
    const uint32_t i = guest_arg(0);
    record_248_set_row_third(GUEST_U32(g_ecx), i, *GUEST(const float, g_esp + 8u));
    g_eax = i;
    guest_return(8);
}

int records_writes_record_248_set_row_third(GuestRange *out, int max)
{
    const uint32_t row = guest_arg(0) * (uint32_t)sizeof(Record248RowThird);
    return add_write_range(out, max, 0, record_248_address(GUEST_U32(g_ecx)) + row
                           + (uint32_t)offsetof(Record248RowsThird, row[0].third), sizeof(float));
}

/* Yet another view of a Record248: 12-byte entries from +0x180. */
typedef struct { uint8_t unknown_0x000[0x180]; Record248Entry entry[16]; } Record248Entries180;
_Static_assert(sizeof(Record248Entries180) <= sizeof(Record248), "Record248Entries180 fits");

/* 0x000FF1C0: the address of entry i of this one's record. */
static uint32_t record_248_entry12(uint32_t index, uint32_t i)
{
    return record_248_address(index) + (uint32_t)offsetof(Record248Entries180, entry) + i * (uint32_t)sizeof(Record248Entry);
}

void records_glue_record_248_entry12(void)
{
    uint32_t index = GUEST_U32(g_ecx);
    g_eax = record_248_entry12(index, guest_arg(0));
    g_edx = record_248_table();          /* residue: the table, the record */
    guest_return(4);
}

/* 0x000FF3C0: switch a Record248 handle on or off. Switching a live handle
 * off zeroes the record's first two floats and marks it dirty. */
static void set_flag_4_record(Record248Handle *h, uint8_t on)
{
    if (!on && h->live) {
        Record248 *r = GUEST(Record248, record_248_address(h->index));
        memset(&r->tail.at_1f8.value[0], 0, 8);
        r->tail.at_1f8.dirty = 1;
    }
    h->live = on;
}

void records_glue_set_flag_4_record(void)
{
    uint8_t on = *GUEST(uint8_t, g_esp + 4u);
    set_flag_4_record(GUEST(Record248Handle, g_ecx), on);
    if (!on)
        g_eax = record_248_table();      /* residue */
    guest_return(4);
}

int records_writes_set_flag_4_record(GuestRange *out, int max)
{
    uint32_t s = g_ecx, r;
    int n = add_write_range(out, max, 0, s + 4u, 1);
    if (*GUEST(uint8_t, g_esp + 4u) || !*GUEST(uint8_t, s + 4u))
        return n;
    r = GUEST_U32(s) * 0x248u + GUEST_U32(RECORD_248_TABLE);
    n = add_write_range(out, max, n, r + 0x1F8u, 8);
    return add_write_range(out, max, n, r + 0x246u, 1);
}

/* 0x000FF110: does this handle's Record248 have a nonzero field_0x08? */
static bool record_248_has_8(const Record248Handle *h)
{
    return GUEST(const Record248, record_248_address(h->index))->field_0x08 != 0;
}

void records_glue_record_248_has_8(void)
{
    const Record248Handle *h = GUEST(Record248Handle, g_ecx);
    bool has = record_248_has_8(h);
    g_edx = record_248_table();          /* residue: al only, over index * 0x248 */
    g_eax = ((h->index * (uint32_t)sizeof(Record248)) & ~0xFFu) | has;
    guest_return(0);
}

/* 0x000FD600: when bit 0 of the flags byte (+0x88) is set, for each of the
 * first four records ask the slot reset 0x000FFA70 (not readable yet: it marks
 * as pending, and clears, every one of the record's sixteen slots whose number
 * is not in the list) to run on the record that record's first dword names,
 * with this object's list (+0x8C: a count, then the slot numbers at +8).
 * Returns whether the loop ran, and the last callee's result (0). */
#define RECORD_SLOT_RESET_VA 0x000FFA70u
#define RECORD_COUNT_RESET   4

typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint8_t  flags;              /* +0x88 */
    uint8_t  unknown_0x89[3];
    uint8_t  slot_list[0x0C];    /* +0x8C  { count, unknown, slot numbers pointer } */
} RecordOwner;
_Static_assert(offsetof(RecordOwner, flags) == 0x88, "RecordOwner layout");
_Static_assert(offsetof(RecordOwner, slot_list) == 0x8C, "RecordOwner layout");

static bool owner_reset_record_slots(uint32_t owner_va, uint32_t *callee_result)
{
    uint32_t list_va = owner_va + offsetof(RecordOwner, slot_list);
    if (!(GUEST(const RecordOwner, owner_va)->flags & 1u))
        return false;
    for (uint32_t i = 0; i < RECORD_COUNT_RESET; i++) {
        uint32_t record_va = record_248_address(i);
        *callee_result = guest_thiscall(RECORD_SLOT_RESET_VA, record_va, 1, &list_va);
    }
    return true;
}

void records_glue_owner_reset_record_slots(void)
{
    uint32_t result;
    if (owner_reset_record_slots(g_ecx, &result))
        g_eax = result;
    guest_return(0);
}

/* the record each of the four names (the callee's target), whole */
int records_writes_owner_reset_record_slots(GuestRange *out, int max)
{
    int n = 0;
    if (!(GUEST(const RecordOwner, g_ecx)->flags & 1u))
        return 0;
    for (uint32_t i = 0; i < RECORD_COUNT_RESET; i++) {
        uint32_t target = record_248_address(GUEST_U32(record_248_address(i)));
        bool seen = false;
        for (uint32_t j = 0; j < i; j++)
            seen |= record_248_address(GUEST_U32(record_248_address(j))) == target;
        if (!seen)
            n = add_write_range(out, max, n, target, sizeof(Record248));
    }
    return n;
}

/* ---------------------------------------------------------------- slots a list does not name */

/* The view of a Record248 this routine uses: sixteen 0x14-byte slots from +0x14, then four
 * 12-byte entries (their first word is the one it clears). */
typedef struct { uint32_t first; uint32_t unknown_0x04; uint8_t pending; uint8_t unknown_0x09[0x0B]; } Record248Slot;
typedef struct { uint32_t cleared; uint32_t unknown_0x04[2]; } Record248Cleared;
typedef struct {
    uint8_t          unknown_0x00[0x14];
    Record248Slot    slot[16];       /* +0x14 */
    Record248Cleared cleared[4];     /* +0x154 */
} Record248Slots;
_Static_assert(offsetof(Record248Slots, slot) == 0x14, "Record248Slots layout");
_Static_assert(offsetof(Record248Slots, cleared) == 0x154, "Record248Slots layout");
_Static_assert(sizeof(Record248Slot) == 0x14 && sizeof(Record248Cleared) == 0x0C, "Record248Slots layout");

typedef struct { uint32_t record_index; } RecordHandle;                       /* its first word */
typedef struct { int32_t count; uint32_t unknown_0x04; uint32_t items; } SlotNumberList;   /* items: uint32_t[count] */
_Static_assert(offsetof(SlotNumberList, items) == 0x08, "SlotNumberList layout");

/* 0x000FFA70: in the record the handle names, every slot whose number the list does not hold
 * is marked pending and its first word cleared; the four cleared entries are cleared whatever
 * the list says. Returns 0. */
static uint32_t record_mark_unlisted_slots(const RecordHandle *handle, const SlotNumberList *list)
{
    Record248Slots *record = GUEST(Record248Slots, record_248_address(handle->record_index));

    for (uint32_t number = 0; number < 16; number++) {
        bool listed = false;
        for (int32_t i = 0; i < list->count && !listed; i++)
            listed = GUEST(const uint32_t, list->items)[i] == number;
        if (!listed) {
            record->slot[number].pending = 1;
            record->slot[number].first = 0;
        }
    }
    for (int i = 0; i < 4; i++)
        record->cleared[i].cleared = 0;
    return 0;
}

/* thiscall, (number list); ret 4 */
void records_glue_record_mark_unlisted_slots(void)
{
    g_eax = record_mark_unlisted_slots(GUEST(const RecordHandle, g_ecx), GUEST(const SlotNumberList, guest_arg(0)));
    guest_return(4);
}

/* the slots and the cleared entries of the record, whole */
int records_writes_record_mark_unlisted_slots(GuestRange *out, int max)
{
    uint32_t record = record_248_address(GUEST(const RecordHandle, g_ecx)->record_index);
    return add_write_range(out, max, 0, record + (uint32_t)offsetof(Record248Slots, slot),
                           (uint32_t)(offsetof(Record248Slots, cleared) + sizeof(((Record248Slots *)0)->cleared)
                                      - offsetof(Record248Slots, slot)));
}

/* ---------------------------------------------------------------- a control held down repeats */

/* The controller's analog controls in its record: how far each is pressed now and was before, and when it
 * counts as pressed again. (0x000FFA70 clears the last word of the first four: `cleared` above.) */
typedef struct { float now, before; uint32_t repeat_at; } HeldControl;
typedef struct { uint8_t unknown_0x000[0x14C]; HeldControl control[4]; } ControllerRecord;
_Static_assert(offsetof(ControllerRecord, control[0].repeat_at) == 0x154, "ControllerRecord layout");
_Static_assert(sizeof(HeldControl) == 0x0C, "HeldControl size");
#define CONTROLLER_CLOCK_VA 0x000D83E0u      /* () -> milliseconds, from the processor's counter */
enum { REPEAT_AFTER_MS = 500, REPEAT_EVERY_MS = 100 };

static uint32_t controller_clock(void) { return guest_thiscall(CONTROLLER_CLOCK_VA, 0, 0, NULL); }

/* 0x000FF090: does a control count as pressed in this step: it passes one half now, or has been past it for
 * half a second and then every tenth of a second. A control let go never does. */
static bool control_pressed_or_repeats(HeldControl *control, float now, float before)
{
    const float half = *GUEST(const float, 0x0023524Cu);     /* 0.5 */
    if (!(now >= half))
        return false;
    if (half > before) {
        control->repeat_at = controller_clock() + REPEAT_AFTER_MS;
        return true;
    }
    if (!control->repeat_at || controller_clock() <= control->repeat_at)
        return false;
    control->repeat_at = controller_clock() + REPEAT_EVERY_MS;
    return true;
}

/* It reads the clock, which gives a second run another answer: this one always declines. */
int records_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* thiscall (which control, now, before), ret 0xC, one saved register; al is the result */
void records_glue_control_pressed_or_repeats(void)
{
    const uint32_t entry = g_esp, which = guest_arg(0);
    HeldControl *control = &GUEST(ControllerRecord, g_ecx)->control[which];
    const float now = *GUEST(const float, entry + 8u), before = *GUEST(const float, entry + 12u);
    g_esp = entry - 4u;
    const bool pressed = control_pressed_or_repeats(control, now, before);
    g_eax = (g_eax & ~0xFFu) | (pressed ? 1u : 0u);
    g_esp = entry;
    guest_return(12);
}

/* 0x000FEFD0: note that `self` uses record `index`: zero the record's first
 * two float entries (marking it dirty when it is live), then register the
 * pair in the global registry at *0x00258474 — an object already listed gets
 * its record index refreshed, a new one takes a node from the registry's free
 * range and is appended, and an exhausted range leaves the registry alone.
 * Returns the registry header. */
#define UPDATE_REGISTRY_VA 0x00258474u

typedef struct {
    uint32_t first;              /* +0x00  first node (the walk starts here) */
    uint32_t tail;               /* +0x04 */
    uint32_t used;               /* +0x08  nodes taken so far */
    uint32_t limit;              /* +0x0C  nodes available */
    uint8_t  unknown_0x10[0xC];
    uint32_t free_nodes;         /* +0x1C  free-node chain head */
    uint32_t count;              /* +0x20 */
} UpdateRegistry;
typedef struct {
    uint32_t next;               /* +0x00 */
    uint32_t prev;               /* +0x04 */
    uint32_t key;                /* +0x08  the registered object */
    uint32_t value;              /* +0x0C  the record index */
} UpdateNode;
_Static_assert(offsetof(UpdateRegistry, free_nodes) == 0x1C, "UpdateRegistry layout");
_Static_assert(offsetof(UpdateRegistry, count) == 0x20, "UpdateRegistry layout");

static uint32_t record_use_register(uint32_t self, uint32_t index)
{
    const uint32_t record = record_248_address(index);
    for (uint32_t i = 0; i < 2; i++)
        record_248_set_float(GUEST(Record248Handle, record), i, 0);

    const uint32_t hdr = GUEST_U32(UPDATE_REGISTRY_VA);
    UpdateRegistry *reg = GUEST(UpdateRegistry, hdr);
    uint32_t node = reg->first;
    while (node != hdr) {
        UpdateNode *n = GUEST(UpdateNode, node);
        if (n->key == self) {
            if (node + 8u) {                 /* the original's never-taken guard (kept) */
                *GUEST(uint32_t, node + (uint32_t)offsetof(UpdateNode, value)) = index;
                return hdr;
            }
            break;
        }
        node = n->next;
    }
    if (reg->used == reg->limit)
        return hdr;                          /* no node to be had */
    const uint32_t fresh = reg->free_nodes;
    const uint32_t tail = reg->tail;
    reg->used++;
    reg->free_nodes = GUEST_U32(fresh);      /* the chain's next sits at the node's +0 */
    UpdateNode *n = GUEST(UpdateNode, fresh);
    n->next = hdr;
    n->prev = tail;
    n->key = self;
    n->value = index;
    *GUEST(uint32_t, tail) = fresh;
    reg->tail = fresh;
    reg->count++;
    return hdr;
}

/* thiscall (self), edx = the record index; ret 0; eax = the registry header */
void records_glue_record_use_register(void)
{
    const uint32_t self = g_ecx;
    const uint32_t index = g_edx;
    g_eax = record_use_register(self, index);
    guest_return(0);
}

int records_writes_record_use_register(GuestRange *out, int max)
{
    const uint32_t record = record_248_address(g_edx);
    int n = 0;
    if (*GUEST(const uint8_t, record + 4u)) {      /* live: the two entries and the dirty byte */
        /* the callee writes through the record's own index (its first dword) */
        const uint32_t own = record_248_address(GUEST_U32(record));
        n = add_write_range(out, max, 0, own + (uint32_t)offsetof(Record248, tail.at_1f8.value), 8);
        n = add_write_range(out, max, n, own + (uint32_t)offsetof(Record248, tail.at_1f8.dirty), 1);
    }
    const uint32_t hdr = GUEST_U32(UPDATE_REGISTRY_VA);
    const UpdateRegistry *reg = GUEST(const UpdateRegistry, hdr);
    uint32_t node = reg->first;
    while (node != hdr) {
        const UpdateNode *nd = GUEST(const UpdateNode, node);
        if (nd->key == g_ecx && node + 8u)
            return add_write_range(out, max, n, node + (uint32_t)offsetof(UpdateNode, value), 4);
        node = nd->next;
    }
    n = add_write_range(out, max, n, hdr + (uint32_t)offsetof(UpdateRegistry, tail),
                        (uint32_t)(offsetof(UpdateRegistry, limit) + 4 - offsetof(UpdateRegistry, tail)));
    n = add_write_range(out, max, n, hdr + (uint32_t)offsetof(UpdateRegistry, free_nodes), 8);
    if (reg->used != reg->limit) {
        n = add_write_range(out, max, n, reg->tail, 4);
        n = add_write_range(out, max, n, reg->free_nodes, sizeof(UpdateNode));
    }
    return n;
}

/* 0x000FF280: construct a Record248 in place: stamp the caller's index and
 * live byte, then zero the head entry array (16 x 0x14 at +0x0C), the tail
 * entry block through +0x17C, the dirty byte, and the two float runs behind
 * mem_fill. thiscall, 1 stack arg; ret 4; eax = self. */
#define MEM_FILL_FF280_VA 0x000D51D0u

typedef struct {
    uint8_t  flag_0x00;
    uint8_t  pad_0x01[3];
    float    f_0x04;
    uint32_t d_0x08;
    float    f_0x0C;
    uint8_t  flag_0x10;
    uint8_t  pad_0x11[3];
} Rec248HeadEntry;
_Static_assert(sizeof(Rec248HeadEntry) == 0x14, "Rec248HeadEntry");

static uint32_t construct_record_248(uint32_t self, uint32_t index)
{
    Record248Handle *h = GUEST(Record248Handle, self);
    Record248 *r = GUEST(Record248, self);
    Rec248HeadEntry *e = GUEST(Rec248HeadEntry, self + (uint32_t)offsetof(Record248, unknown_0x00C));
    const uint32_t fill_a[1] = { 8u }, fill_b[1] = { 0x46u };
    h->index = index;
    h->live = 1u;
    r->field_0x08 = 0u;
    for (uint32_t i = 0; i < 16u; i++) {
        e[i].flag_0x00 = 0u; e[i].f_0x04 = 0.0f; e[i].d_0x08 = 0u;
        e[i].f_0x0C = 0.0f; e[i].flag_0x10 = 0u;
    }
    for (uint32_t i = 0; i < 4u; i++) {
        r->tail.entry[i].value = 0.0f;
        r->tail.entry[i].unknown_0x04[0] = 0u;
        r->tail.entry[i].unknown_0x04[1] = 0u;
    }
    r->tail.at_17c.field_0x17C = 0u;
    r->tail.at_1f8.dirty = 0u;
    guest_call(MEM_FILL_FF280_VA, self + (uint32_t)offsetof(Record248, tail.at_1f8.value), 0, 1, fill_a);
    guest_call(MEM_FILL_FF280_VA, self + (uint32_t)offsetof(Record248, tail.at_1f8.value) + 8u, 0, 1, fill_b);
    return self;
}

void records_glue_construct_record_248(void)
{
    g_eax = construct_record_248(g_ecx, guest_arg(0));
    guest_return(4);
}

int records_writes_construct_record_248(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x248u);
}

/* 0x000FF390: construct four consecutive Record248s, numbered 0 to 3 (0x000FF280 each); a
 * record that would sit at address 0 is skipped (kept). Returns the first one. */
enum { RECORD_248_SET_COUNT = 4 };

static uint32_t construct_record_248_set(uint32_t self)
{
    for (uint32_t i = 0; i < RECORD_248_SET_COUNT; i++) {
        const uint32_t record = self + i * (uint32_t)sizeof(Record248);
        if (record)
            construct_record_248(record, i);
    }
    return self;
}

/* thiscall, no arguments; eax = this */
void records_glue_construct_record_248_set(void)
{
    g_eax = construct_record_248_set(g_ecx);
    guest_return(0);
}

int records_writes_construct_record_248_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, RECORD_248_SET_COUNT * (uint32_t)sizeof(Record248));
}

/* 0x000FEF30: find the node in the list at *0x258474 whose key at +8 is
 * `self`, zero its record's first two floats through the record routines,
 * unlink it, and push it onto the list's free stack. thiscall; ret 0. */
#define LIST_258474_VA     0x00258474u
#define RECORD_AT_FEF30_VA  0x000FF250u
#define RECORD_SET_FEF30_VA 0x000FF1E0u

typedef struct {
    uint32_t next_0x00;
    uint32_t prev_0x04;
    uint32_t key_0x08;
    uint32_t rec_0x0C;
} Node258474;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t count_0x08;
    uint8_t  unknown_0x0C[0x1C - 0x0C];
    uint32_t top_0x1C;
    uint32_t in_use_0x20;
} List258474;
_Static_assert(offsetof(List258474, count_0x08) == 8, "List258474");
_Static_assert(offsetof(List258474, top_0x1C) == 0x1C, "List258474");
_Static_assert(offsetof(List258474, in_use_0x20) == 0x20, "List258474");

static void list_retire_node(uint32_t key)
{
    const uint32_t head_va = GUEST_U32(LIST_258474_VA);
    const Node258474 *head = GUEST(const Node258474, head_va);
    uint32_t n_va = head->next_0x00;
    while (n_va != head_va) {
        const Node258474 *n = GUEST(const Node258474, n_va);
        if (n->key_0x08 == key)
            break;
        n_va = n->next_0x00;
    }
    if (n_va == head_va)
        return;
    {
        Node258474 *n = GUEST(Node258474, n_va);
        const uint32_t rec = record_248_address(n->rec_0x0C);
        const uint32_t args0[2] = { 0u, 0u }, args1[2] = { 1u, 0u };
        guest_call(RECORD_SET_FEF30_VA, rec, 0, 2, args0);
        guest_call(RECORD_SET_FEF30_VA, rec, 0, 2, args1);
        GUEST(Node258474, n->prev_0x04)->next_0x00 = n->next_0x00;
        GUEST(Node258474, n->next_0x00)->prev_0x04 = n->prev_0x04;
        {
            List258474 *l = GUEST(List258474, GUEST_U32(LIST_258474_VA));
            n->next_0x00 = l->top_0x1C;
            n->prev_0x04 = 0u;
            l->count_0x08 -= 1u;
            l->top_0x1C = n_va;
            l->in_use_0x20 -= 1u;
        }
    }
}

void records_glue_retire_record_node(void)
{
    list_retire_node(g_ecx);
    guest_return(0);
}

int records_writes_retire_record_node(GuestRange *out, int max)
{
    const uint32_t head_va = GUEST_U32(LIST_258474_VA);
    const Node258474 *head = GUEST(const Node258474, head_va);
    uint32_t n_va = head->next_0x00;
    while (n_va != head_va) {
        const Node258474 *n = GUEST(const Node258474, n_va);
        if (n->key_0x08 == g_ecx)
            break;
        n_va = n->next_0x00;
    }
    if (n_va == head_va)
        return add_write_range(out, max, 0, head_va, 4u);  /* read-only path: flip byte */
    {
        const Node258474 *n = GUEST(const Node258474, n_va);
        /* the callee writes through the record's own index (its first dword) */
        const uint32_t rec = record_248_address(GUEST_U32(record_248_address(n->rec_0x0C)));
        const uint32_t l_va = GUEST_U32(LIST_258474_VA);
        int n2 = add_write_range(out, max, 0, n_va, 8u);
        n2 = add_write_range(out, max, n2, n->prev_0x04, 4u);
        n2 = add_write_range(out, max, n2, n->next_0x00 + 4u, 4u);
        n2 = add_write_range(out, max, n2, l_va + 8u, 4u);
        n2 = add_write_range(out, max, n2, l_va + 0x1Cu, 8u);
        n2 = add_write_range(out, max, n2, rec + 0x1F8u, 8u);
        return add_write_range(out, max, n2, rec + 0x246u, 1u);
    }
}

/* 0x001146D0: step the pairs of curves that play for a controller by dt, and give their sum to the
 * record with the key 9495435D as its floats 0 and 1 (the two motors of a pad, it seems). */
#define MOTOR_RECORD_KEY      0x9495435Du
#define RECORD_BY_KEY_VA      0x000FEF00u   /* ecx = the key: the record, or 0 */
#define RECORD_SET_FLOAT_VA   0x000FF1E0u   /* thiscall (number, value) */
#define MOTOR_SUM_CLEAR_VA    0x00114740u   /* thiscall: two zeros */
#define CURVE_PLAYER_STEP_VA  0x001147E0u   /* thiscall (dt, sum): adds what it plays to the sum */
enum { MOTOR_CURVE_ON = 1, MOTORS = 2 };
typedef struct { uint8_t flags; uint8_t unknown_0x01[3]; uint32_t curve; float time; uint32_t key; uint8_t unknown_0x10[0x0C]; } MotorCurve;
_Static_assert(sizeof(MotorCurve) == 0x1C, "MotorCurve size");
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t capacity;
    uint32_t curves;             /* +0x0C  MotorCurve[] */
    uint32_t sum[MOTORS];        /* +0x10  floats, moved as bits */
} MotorCurves;
_Static_assert(offsetof(MotorCurves, sum) == 0x10, "MotorCurves layout");

static void motor_curves_step(uint32_t set_va, uint32_t dt)
{
    const MotorCurves *set = GUEST(const MotorCurves, set_va);
    const uint32_t step[2] = { dt, set_va + (uint32_t)offsetof(MotorCurves, sum) };
    guest_thiscall(MOTOR_SUM_CLEAR_VA, step[1], 0, NULL);
    for (int32_t i = 0; i < set->count; i++)
        if (GUEST(const MotorCurve, set->curves)[i].flags & MOTOR_CURVE_ON)
            guest_thiscall(CURVE_PLAYER_STEP_VA, set->curves + (uint32_t)i * (uint32_t)sizeof(MotorCurve), 2, step);

    const uint32_t record = guest_thiscall(RECORD_BY_KEY_VA, MOTOR_RECORD_KEY, 0, NULL);
    for (uint32_t motor = 0; record && motor < MOTORS; motor++) {
        const uint32_t value[2] = { motor, set->sum[motor] };
        guest_thiscall(RECORD_SET_FLOAT_VA, record, 2, value);
    }
}

/* thiscall, one argument, ret 4, four saved registers; the caller reads no result */
void records_glue_motor_curves_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 16u;
    motor_curves_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* The sum, each playing curve's place, and in the record the two floats and the byte that says
 * they changed. The record is looked for as 0x000FEF00 does. */
typedef struct { uint32_t next, prev, key, index; } MotorKeyNode;
#define RECORD_KEYS_VA        0x00258474u   /* the address of the list's head */

int records_writes_motor_curves_step(GuestRange *out, int max)
{
    const MotorCurves *set = GUEST(const MotorCurves, g_ecx);
    const uint32_t head = GUEST_U32(RECORD_KEYS_VA);
    uint32_t node = GUEST(const MotorKeyNode, head)->next;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(MotorCurves, sum), sizeof set->sum);
    for (int32_t i = 0; i < set->count && n >= 0; i++)
        if (GUEST(const MotorCurve, set->curves)[i].flags & MOTOR_CURVE_ON)
            n = add_write_range(out, max, n, set->curves + (uint32_t)i * (uint32_t)sizeof(MotorCurve), sizeof(MotorCurve));
    while (node != head && GUEST(const MotorKeyNode, node)->key != MOTOR_RECORD_KEY)
        node = GUEST(const MotorKeyNode, node)->next;
    if (node == head || n < 0)
        return n;
    const Record248Handle *handle = GUEST(const Record248Handle, record_248_address(GUEST(const MotorKeyNode, node)->index));
    if (!handle->live)
        return n;
    const uint32_t record = record_248_address(handle->index);
    n = add_write_range(out, max, n, record + (uint32_t)offsetof(Record248, tail.at_1f8.value), MOTORS * (uint32_t)sizeof(float));
    return add_write_range(out, max, n, record + (uint32_t)offsetof(Record248, tail.at_1f8.dirty), sizeof(uint8_t));
}

/* ---- the controllers' vibration, switched by the game's Lua ---- */

#define VIBRATION_STATE_PTR_VA 0x00258548u   /* -> VibrationState */
#define LUA_ARG_IS_NIL_VA      0x00139490u   /* thiscall on the Lua state (argument number); al */
#define RECORD_BY_NUMBER_VA    0x000FF250u   /* ecx = the number */
#define RECORD_SWITCH_VA       0x000FF3C0u   /* thiscall (on: a byte) */
#define RECORDS_SWITCHED       4u
typedef struct { uint32_t unknown_0x00; uint8_t on; } VibrationState;                     /* +0x04 */

/* 0x000FFC60 (a routine the Lua calls): on unless the argument is nil. */
static void lua_vibration_state_switch(uint32_t lua)
{
    const uint32_t first = 1;
    const bool is_nil = (guest_thiscall(LUA_ARG_IS_NIL_VA, lua, 1, &first) & 0xFFu) != 0;
    GUEST(VibrationState, GUEST_U32(VIBRATION_STATE_PTR_VA))->on = !is_nil;
}

/* ecx = the Lua state; plain ret; the number of results: none */
void records_glue_lua_vibration_state_switch(void)
{
    lua_vibration_state_switch(g_ecx);
    g_eax = 0;
    guest_return(0);
}

int records_writes_lua_vibration_state_switch(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(VIBRATION_STATE_PTR_VA) + (uint32_t)offsetof(VibrationState, on),
                           sizeof(uint8_t));
}

/* 0x00100960 (a routine the Lua calls): the first four records switched on, or off when the argument
 * is nil. Each record starts with its own handle (its number and whether it is on). */
static void lua_records_switch(uint32_t lua)
{
    const uint32_t first = 1;
    const bool is_nil = (guest_thiscall(LUA_ARG_IS_NIL_VA, lua, 1, &first) & 0xFFu) != 0;
    /* only the byte is set in what is pushed; the rest is the Lua state's address, not looked at */
    const uint32_t on = (lua & ~0xFFu) | (is_nil ? 0u : 1u);
    for (uint32_t i = 0; i < RECORDS_SWITCHED; i++)
        guest_thiscall(RECORD_SWITCH_VA, guest_thiscall(RECORD_BY_NUMBER_VA, i, 0, NULL), 1, &on);
}

void records_glue_lua_records_switch(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    lua_records_switch(g_ecx);
    g_esp = entry;
    g_eax = 0;
    guest_return(0);
}

/* whether each is on, and what switching it off clears in the record its handle names */
int records_writes_lua_records_switch(GuestRange *out, int max)
{
    int n = 0;
    for (uint32_t i = 0; i < RECORDS_SWITCHED; i++) {
        const uint32_t handle_va = record_248_address(i);
        const uint32_t record = record_248_address(GUEST(const Record248Handle, handle_va)->index);
        n = add_write_range(out, max, n, handle_va + (uint32_t)offsetof(Record248Handle, live), sizeof(uint8_t));
        n = add_write_range(out, max, n, record + (uint32_t)offsetof(Record248, tail.at_1f8.value), 2u * (uint32_t)sizeof(float));
        n = add_write_range(out, max, n, record + (uint32_t)offsetof(Record248, tail.at_1f8.dirty), sizeof(uint8_t));
    }
    return n;
}

/* 0x000FF430: open and close the controllers of the four ports whose bits are set in `ports`; each one
 * opened or closed leaves an event for the game. */
#define XINPUT_OPEN_VA            0x00221653u    /* stdcall (type, port, 0, 0) -> handle, 0 when there is none */
#define XINPUT_CLOSE_VA           0x002216A9u    /* stdcall (handle) */
#define XDEVICE_TYPE_GAMEPAD_VA   0x0021F92Cu
#define CONTROLLER_EVENT_ADD_VA   0x000FF340u    /* thiscall on the record (what) */
enum { CONTROLLER_PORTS = 4, CONTROLLER_EVENTS = 10, CONTROLLER_CAME = 0, CONTROLLER_WENT = 1 };
typedef struct { uint32_t port, what, unknown_0x08; } ControllerEvent;
typedef struct {
    uint32_t        port;            /* +0x000 */
    uint32_t        unknown_0x004;
    uint32_t        handle;          /* +0x008  0: not open */
    uint8_t         unknown_0x00C[0x17C - 0x0C];
    uint32_t        event_count;     /* +0x17C */
    ControllerEvent events[CONTROLLER_EVENTS];   /* +0x180 */
    uint8_t         unknown_0x1F8[0x246 - 0x1F8];
    uint8_t         changed;         /* +0x246 */
} PortRecord;
_Static_assert(offsetof(PortRecord, events) == 0x180, "PortRecord layout");
_Static_assert(offsetof(PortRecord, changed) == 0x246, "PortRecord layout");
_Static_assert(sizeof(PortRecord) == sizeof(Record248), "PortRecord size");

static void controller_open(uint32_t record_va)
{
    PortRecord *c = GUEST(PortRecord, record_va);
    const uint32_t open[4] = { XDEVICE_TYPE_GAMEPAD_VA, c->port, 0, 0 }, what = CONTROLLER_CAME;
    c->handle = guest_call(XINPUT_OPEN_VA, 0, 0, 4, open);
    if (!c->handle)
        return;
    guest_thiscall(CONTROLLER_EVENT_ADD_VA, record_va, 1, &what);
    c->changed = 1;
}

static void controller_close(uint32_t record_va)
{
    PortRecord *c = GUEST(PortRecord, record_va);
    const uint32_t handle = c->handle;
    guest_call(XINPUT_CLOSE_VA, 0, 0, 1, &handle);
    c->handle = 0;
    if (c->event_count >= CONTROLLER_EVENTS)
        return;
    c->events[c->event_count].port = c->port;
    c->events[c->event_count].what = CONTROLLER_WENT;
    c->event_count++;
}

static void controllers_open_close(uint32_t ports, bool open)
{
    for (uint32_t i = 0; i < CONTROLLER_PORTS; i++) {
        if (!(ports & 1u << i))
            continue;
        const uint32_t record_va = record_248_address(i);
        const bool is_open = GUEST(const PortRecord, record_va)->handle != 0;
        if (open && !is_open)
            controller_open(record_va);
        else if (!open && is_open)
            controller_close(record_va);
    }
}

/* (ports, open); ret 8; no result. The system calls write into the drivers' memory. */
void records_glue_controllers_open_close(void)
{
    const uint32_t entry = g_esp, ports = guest_arg(0);
    const bool open = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 12u;
    controllers_open_close(ports, open);
    g_esp = entry;
    guest_return(8);
}

/* 0x000F8580: start the controllers: tell the system there may be four, wait until it has looked for
 * them, and open those it found. */
#define XINIT_DEVICES_VA          0x0022155Du    /* stdcall (count, XdevicePreallocType *) */
#define XDEVICE_LOOKING_VA        0x00220990u    /* () -> 1 while it looks */
#define CONTROLLERS_BEGIN_VA      0x000FEFB0u    /* (): the names' list, and the first opening */
enum { XDEVICE_ENUMERATION_BUSY = 1 };
typedef struct { uint32_t type, count; } XDevicePreallocType;

static void controllers_start(uint32_t types_va)
{
    const uint32_t init[2] = { 1, types_va };
    *GUEST(XDevicePreallocType, types_va) = (XDevicePreallocType){ XDEVICE_TYPE_GAMEPAD_VA, CONTROLLER_PORTS };
    guest_call(XINIT_DEVICES_VA, 0, 0, 2, init);
    while (guest_call(XDEVICE_LOOKING_VA, 0, 0, 0, NULL) == XDEVICE_ENUMERATION_BUSY)
        ;
    guest_call(CONTROLLERS_BEGIN_VA, 0, 0, 0, NULL);
}

/* no arguments; plain ret; no result; the types are a local under the return address */
void records_glue_controllers_start(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof(XDevicePreallocType);
    controllers_start(g_esp);
    g_esp = entry;
    guest_return(0);
}
