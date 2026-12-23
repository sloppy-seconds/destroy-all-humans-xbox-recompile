/*
 * State reached through global pointers.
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
#include "types/geometry.h"
#include "types/timing.h"
#include "types/node_classes.h"
#include "types/global_objects.h"


/* 0x00012A70: one of the two global flag words (0x00235C80 when +0xF4 is
 * set, else 0x00235C84) with bits 0x11104 added. small.c has the same with
 * 0x10F02. */
typedef struct { uint8_t unknown_0x00[0xF4]; uint32_t field_0xF4; } FlagsByF4;
_Static_assert(offsetof(FlagsByF4, field_0xF4) == 0xF4, "FlagsByF4 layout");

static uint32_t flags_by_f4(const FlagsByF4 *o)
{
    return GUEST_U32(o->field_0xF4 ? 0x00235C80u : 0x00235C84u) | 0x11104u;
}

void globals_glue_flags_by_f4(void) { g_eax = flags_by_f4(GUEST(FlagsByF4, g_ecx)); guest_return(0); }
/* 0x00122CF0: is the signed 16-bit global at 0x002591AC >= 0? */
#define GLOBAL_2591AC_VA 0x002591ACu

static bool global_2591ac_nonneg(void) { return *GUEST(int16_t, GLOBAL_2591AC_VA) >= 0; }

void globals_glue_global_2591ac_nonneg(void) { g_eax = global_2591ac_nonneg(); guest_return(0); }

/* 0x00122CE0: is the global at 0x00286804 > 0 (signed)? */
#define GLOBAL_286804_VA 0x00286804u

static bool global_286804_positive(void) { return (int32_t)GUEST_U32(GLOBAL_286804_VA) > 0; }

void globals_glue_global_286804_positive(void)
{
    g_eax = global_286804_positive();
    g_ecx = GUEST_U32(GLOBAL_286804_VA);     /* residue */
    guest_return(0);
}

/* 0x0005A600: the value of the entry after the current one, in a table of
 * 24-byte entries that starts at the object *0x00248090 itself (its current
 * index at +0x4D8 overlaps the table's later entries). ST0. */
#define TABLE_248090_HOLDER 0x00248090u

typedef struct { float value; uint32_t unknown_0x04[5]; } Entry24;
typedef struct { uint8_t unknown_0x000[0x4D8]; uint32_t current; } Table248090;  /* +0x4D8 */
_Static_assert(sizeof(Entry24) == 24, "Entry24 size");
_Static_assert(offsetof(Table248090, current) == 0x4D8, "Table248090 layout");

static float table_248090_next_float(uint32_t table_va)
{
    uint32_t next = GUEST(const Table248090, table_va)->current + 1u;
    return GUEST(const Entry24, table_va)[next].value;
}

void globals_glue_table_248090_next_float(void)
{
    uint32_t table = GUEST_U32(TABLE_248090_HOLDER);
    double r = table_248090_next_float(table);
    g_ecx = table;                           /* residue: the table, the next index * 3 */
    g_eax = (GUEST(const Table248090, table)->current + 1u) * 3u;
    guest_return(0);
    guest_return_st0(r);
}
/* 0x0006BD30: the object *0x0024883C watches, when that object's child has
 * its active byte set; else 0. */
#define WATCHER_HOLDER 0x0024883Cu

typedef struct { uint8_t unknown_0x00[0xC8]; uint8_t active; } WatchedChild;      /* +0xC8 */
typedef struct { uint32_t unknown_0x00; uint32_t child; } WatchedObject;          /* +0x04: WatchedChild * */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t watched; } Watcher;         /* +0x3C: WatchedObject *, may be 0 */
_Static_assert(offsetof(WatchedChild, active) == 0xC8, "WatchedChild layout");
_Static_assert(offsetof(Watcher, watched) == 0x3C, "Watcher layout");

static const Watcher *watcher(void) { return GUEST(const Watcher, GUEST_U32(WATCHER_HOLDER)); }

static uint32_t active_object_3c(void)
{
    uint32_t o = watcher()->watched;
    if (o && !GUEST(const WatchedChild, GUEST(const WatchedObject, o)->child)->active)
        return 0;
    return o;
}

void globals_glue_active_object_3c(void)
{
    uint32_t o = watcher()->watched;
    g_eax = active_object_3c();
    if (o)
        g_ecx = GUEST(const WatchedObject, o)->child;     /* residue */
    guest_return(0);
}

/* 0x000D81A0: the length of the context owner's range (types/globals.h). */
static uint32_t global_250a9c_span(void)
{
    const ContextStack *c = context_stack();
    return c->range_end - c->range_start;
}

void globals_glue_global_250a9c_span(void)
{
    g_eax = global_250a9c_span();
    g_ecx = context_owner();             /* residue */
    guest_return(0);
}

/* 0x000D81B0: take n bytes from the context owner's range, from the bottom
 * or the top (span_take); 0 when the range is too short. */
static uint32_t context_take(uint32_t n, bool from_bottom)
{
    return span_take(GUEST(Span8, context_owner() + (uint32_t)offsetof(ContextStack, span_start)), n, from_bottom);
}

void globals_glue_context_take(void)
{
    const ContextStack *c = context_stack();
    uint32_t n = g_ecx, lo = c->range_start, hi = c->range_end;
    bool from_bottom = (g_edx & 0xFFu) != 0;
    g_eax = context_take(n, from_bottom);
    g_edx = (n <= hi - lo && from_bottom) ? lo + n : hi;      /* residue, as span_take leaves it */
    guest_return(0);
}

int globals_writes_context_range(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, context_owner() + (uint32_t)offsetof(ContextStack, range_start), 8u);
}

/* 0x000DBA60: take a block of whole 4 KB pages from one end of the context owner's range.
 * The size is rounded up to pages. From the bottom (flag set) the block starts at the next
 * page boundary above the range's start; from the top it ends at the page boundary at or
 * below the range's end. The bytes lost to alignment are taken with it. The caller's
 * record gets the page-aligned address, the size asked for, the lowest address taken
 * and the number of bytes taken. Whether the range had that much left is not looked at (kept). */
#define RANGE_END_SELECT_VA 0x000D8210u    /* ecx = flag (low byte): the range's start or end */
#define CONTEXT_TAKE_VA     0x000D81B0u    /* ecx = bytes, edx = flag (low byte) */
#define PAGE_MASK           0xFFFu

typedef struct { uint32_t pages, requested, taken_start, taken; } PageBlock;

/* The flag is a byte; the two calls get it in the low byte of a register whose other bytes
 * are the caller's, as the original does. */
static void context_take_pages(PageBlock *block, uint32_t requested, uint32_t flag_for_select,
                               uint32_t flag_for_take)
{
    const uint32_t size = (requested + PAGE_MASK) & ~PAGE_MASK;
    const bool from_bottom = (uint8_t)flag_for_take != 0;
    const uint32_t end = guest_thiscall(RANGE_END_SELECT_VA, flag_for_select, 0, NULL);
    uint32_t pages, taken_start, taken;

    if (from_bottom) {
        pages = (end + PAGE_MASK) & ~PAGE_MASK;
        taken = pages - end + size;
        taken_start = end;
    } else {
        pages = (end & ~PAGE_MASK) - size;
        taken = (end & PAGE_MASK) + size;
        taken_start = pages;
    }
    guest_call(CONTEXT_TAKE_VA, taken, flag_for_take, 0, NULL);
    block->taken = taken;
    block->pages = pages;
    block->taken_start = taken_start;
    block->requested = requested;
}

/* stdcall, (record, size, flag byte); ret 0xC; eax = the record */
void globals_glue_context_take_pages(void)
{
    const uint32_t block = guest_arg(0), flag = guest_arg(2) & 0xFFu;
    context_take_pages(GUEST(PageBlock, block), guest_arg(1), (g_ecx & ~0xFFu) | flag, (g_edx & ~0xFFu) | flag);
    g_eax = block;
    guest_return(12);
}

int globals_writes_context_take_pages(GuestRange *out, int max)
{
    int n = globals_writes_context_range(out, max);
    return add_write_range(out, max, n, guest_arg(0), sizeof(PageBlock));
}

/* 0x000D81D0: give a block of n bytes back to the context owner's span: it grows
 * by the block when the block is adjacent to it (span_absorb, 0x000D99E0).
 * Returns what that leaves in the result register. */
#define SPAN_ABSORB_VA 0x000D99E0u

static uint32_t context_release(uint32_t block, uint32_t n)
{
    uint32_t args[2] = { block, n };
    uint32_t span = context_owner() + (uint32_t)offsetof(ContextStack, span_start);

    return guest_thiscall(SPAN_ABSORB_VA, span, 2, args);
}

/* fastcall (block in ecx, n in edx) */
void globals_glue_context_release(void)
{
    g_eax = context_release(g_ecx, g_edx);
    guest_return(0);
}

/* 0x000D9870: give a held block of memory back: when the holder has one, take its start and
 * end out of it (0x000DA4A0, which clears them) and return the bytes between them to the
 * context owner's span (0x000D81D0). Returns 0 when nothing was held, else what the release
 * leaves in the result register. */
#define TAKE_HELD_PAIR_VA   0x000DA4A0u
#define CONTEXT_RELEASE_VA  0x000D81D0u

typedef struct { uint32_t end, start; } HeldBlock;      /* the two locals the take fills in */
typedef struct { uint32_t unknown_0x00; uint32_t start, end; } BlockHolder;
_Static_assert(offsetof(BlockHolder, start) == 4, "BlockHolder layout");

static uint32_t held_block_release(uint32_t holder, uint32_t block_va)
{
    const HeldBlock *block = GUEST(const HeldBlock, block_va);
    uint32_t start_va = block_va + (uint32_t)offsetof(HeldBlock, start);
    uint32_t args[3] = { start_va, block_va + (uint32_t)offsetof(HeldBlock, end), 1 };
    uint32_t taken = guest_call(TAKE_HELD_PAIR_VA, holder, start_va, 3, args);

    if ((taken & 0xFFu) == 0)
        return taken;
    return guest_call(CONTEXT_RELEASE_VA, block->start, block->end - block->start, 0, NULL);
}

/* thiscall, no arguments; plain ret. The two locals are the original's whole frame. */
void globals_glue_held_block_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof(HeldBlock);
    g_eax = held_block_release(g_ecx, g_esp);
    g_esp = entry;
    guest_return(0);
}

int globals_writes_held_block_release(GuestRange *out, int max)
{
    int n = globals_writes_context_range(out, max);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(BlockHolder, start), 2 * sizeof(uint32_t));
}

/* 0x000DBAF0 (a virtual of the package loader): give a request's buffer back to the
 * context owner's span (context_release), its size rounded up to whole 4 KB pages.
 * Nothing when the request has no buffer. */
#define CONTEXT_RELEASE_VA 0x000D81D0u
#define PAGE_BYTES 0x1000u

typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t buffer;             /* +0x08  may be 0 */
    uint32_t size;               /* +0x0C  bytes */
} BufferRequest;
_Static_assert(offsetof(BufferRequest, buffer) == 0x08, "BufferRequest layout");
_Static_assert(offsetof(BufferRequest, size) == 0x0C, "BufferRequest layout");

static void request_buffer_release(const BufferRequest *r)
{
    if (r->buffer)
        guest_call(CONTEXT_RELEASE_VA, r->buffer, (r->size + PAGE_BYTES - 1u) & ~(PAGE_BYTES - 1u), 0, NULL);
}

/* One argument (the request); ret 4; ecx is not read. eax holds the request from here
 * on, unless the span's routine at the bottom of the call puts its own value there. */
void globals_glue_request_buffer_release(void)
{
    g_eax = guest_arg(0);
    request_buffer_release(GUEST(const BufferRequest, g_eax));
    guest_return(4);
}

/* 0x0004C060: follow *0x0025FCEC -> +0x38 -> +0x30 to a value at +0x134; 0
 * when either of the first two links is null. */
#define CHAIN_25FCEC_HOLDER 0x0025FCECu

typedef struct { uint8_t unknown_0x000[0x134]; uint32_t value; } ChainEnd;        /* +0x134 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t end; } ChainMid;            /* +0x30: ChainEnd * */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t mid; } ChainStart;          /* +0x38: ChainMid *, may be 0 */
_Static_assert(offsetof(ChainEnd, value) == 0x134, "ChainEnd layout");
_Static_assert(offsetof(ChainMid, end) == 0x30, "ChainMid layout");
_Static_assert(offsetof(ChainStart, mid) == 0x38, "ChainStart layout");

static uint32_t global_25fcec_chain(void)
{
    uint32_t start = GUEST_U32(CHAIN_25FCEC_HOLDER), mid;
    if (!start || !(mid = GUEST(const ChainStart, start)->mid))
        return 0;
    return GUEST(const ChainEnd, GUEST(const ChainMid, mid)->end)->value;
}

void globals_glue_global_25fcec_chain(void) { g_eax = global_25fcec_chain(); guest_return(0); }

/* 0x00122720: is bit 0 of the flag byte at 0x002867F4 clear? */
#define FLAG_2867F4_VA 0x002867F4u

static bool flag_2867f4_clear(void) { return !(*GUEST(uint8_t, FLAG_2867F4_VA) & 1u); }

void globals_glue_flag_2867f4_clear(void) { g_eax = flag_2867f4_clear(); guest_return(0); }

/* 0x000D7610: exchange the value at +0x44 of the object *0x00250A5C.
 * Returns the old one. */
#define HOLDER_250A5C_VA 0x00250A5Cu

typedef struct { uint8_t unknown_0x00[0x44]; uint32_t value; } Value44;           /* +0x44 */
_Static_assert(offsetof(Value44, value) == 0x44, "Value44 layout");

static uint32_t exchange_250a5c_44(uint32_t v)
{
    Value44 *o = GUEST(Value44, GUEST_U32(HOLDER_250A5C_VA));
    uint32_t old = o->value;
    o->value = v;
    return old;
}

void globals_glue_exchange_250a5c_44(void)
{
    g_eax = exchange_250a5c_44(g_ecx);
    g_edx = GUEST_U32(HOLDER_250A5C_VA); /* residue */
    guest_return(0);
}

int globals_writes_exchange_250a5c_44(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(HOLDER_250A5C_VA) + 0x44u, 4);
}

/* 0x000D81F0: the start or the end of the context stack's span (the end
 * is computed as (end - start) + start). */
static uint32_t global_250a9c_edge(bool start)
{
    const ContextStack *c = context_stack();
    return start ? c->span_start : (c->span_end - c->span_start) + c->span_start;
}

void globals_glue_global_250a9c_edge(void)
{
    bool start = (g_ecx & 0xFFu) != 0;
    g_eax = global_250a9c_edge(start);
    if (!start) {                        /* residue */
        g_ecx = context_owner();
        g_edx = context_stack()->span_start;
    }
    guest_return(0);
}

/* 0x0006ACC0: the object *0x002487A8 links at +0x44, when that one is
 * active; else 0. */
#define HOLDER_2487A8_VA 0x002487A8u

typedef struct { uint8_t unknown_0x00[0xC8]; uint8_t active; } ActiveC8;          /* +0xC8 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t link; } Link44;             /* +0x44: ActiveC8 *, may be 0 */
_Static_assert(offsetof(ActiveC8, active) == 0xC8, "ActiveC8 layout");
_Static_assert(offsetof(Link44, link) == 0x44, "Link44 layout");

static uint32_t active_44_of_2487a8(void)
{
    uint32_t p = GUEST(const Link44, GUEST_U32(HOLDER_2487A8_VA))->link;
    return p && GUEST(const ActiveC8, p)->active ? p : 0u;
}

void globals_glue_active_44_of_2487a8(void)
{
    uint32_t p = GUEST(const Link44, GUEST_U32(HOLDER_2487A8_VA))->link;
    g_eax = active_44_of_2487a8();
    if (p)                               /* residue: the flag in cl */
        g_ecx = (g_ecx & ~0xFFu) | GUEST(const ActiveC8, p)->active;
    guest_return(0);
}

/* The object *0x00250B00: flags and a byte setting. */
#define HOLDER_250B00_VA 0x00250B00u

typedef struct { uint8_t unknown_0x00[0x30]; uint32_t flags; uint8_t setting; } Settings250B00;   /* +0x30, +0x34 */
_Static_assert(offsetof(Settings250B00, setting) == 0x34, "Settings250B00 layout");

static Settings250B00 *settings_250b00(void) { return GUEST(Settings250B00, GUEST_U32(HOLDER_250B00_VA)); }

/* Set bit n of its flags to on. Returns the old flags. */
static uint32_t settings_250b00_set_bit(unsigned n, bool on)
{
    Settings250B00 *s = settings_250b00();
    uint32_t old = s->flags;
    s->flags = (old & ~(1u << n)) | ((uint32_t)on << n);
    return old;
}

/* 0x000D9B30: bit 0 := bit 0 of ecx. al = the old bit. */
void globals_glue_global_250b00_bit0(void)
{
    uint32_t old = settings_250b00_set_bit(0, g_ecx & 1u);
    g_eax = (g_eax & ~0xFFu) | (old & 1u);
    guest_return(0);
}

int globals_writes_global_250b00_30(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(HOLDER_250B00_VA) + 0x30u, 4);
}

/* 0x000D9B50: bit 1 := bit 0 of cl. eax = old >> 1, al reduced to its
 * bit 0 (the old bit). */
void globals_glue_global_250b00_bit1(void)
{
    uint32_t old = settings_250b00_set_bit(1, g_ecx & 1u);
    g_eax = ((old >> 1) & ~0xFFu) | ((old >> 1) & 1u);
    guest_return(0);
}

/* 0x000D9BD0: exchange the byte setting. Returns the old one. */
static uint8_t global_250b00_byte34(uint8_t v)
{
    Settings250B00 *s = settings_250b00();
    uint8_t old = s->setting;
    s->setting = v;
    return old;
}

void globals_glue_global_250b00_byte34(void)
{
    g_eax = (g_eax & ~0xFFu) | global_250b00_byte34((uint8_t)g_ecx);
    guest_return(0);
}

int globals_writes_global_250b00_34(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(HOLDER_250B00_VA) + 0x34u, 1);
}

/* 0x000F8230: select a value, resetting its companion when it changes. */
#define SELECTED_285D18_VA 0x00285D18u

typedef struct { uint32_t selected, companion; } Selection;

static void select_285d18(uint32_t v)
{
    Selection *s = GUEST(Selection, SELECTED_285D18_VA);
    if (s->selected != v) {
        s->selected = v;
        s->companion = 0;
    }
}

void globals_glue_select_285d18(void) { select_285d18(g_ecx); guest_return(0); }

int globals_writes_select_285d18(GuestRange *out, int max) { return add_write_range(out, max, 0, SELECTED_285D18_VA, 8); }

/* 0x000D9950: destructor of an allocator context that owns a stretch of memory: it hands
 * the stretch it holds, if any, back to the context owner's span (context_release) and
 * holds nothing afterwards. The argument (the "delete me too" flag of a destructor) is
 * not read: the memory of the object itself stays. The vtable ends as the base class's. */
#define VTABLE_2338D8 0x002338D8u
#define VTABLE_23399C 0x0023399Cu

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t start;              /* +0x04  the stretch held; 0: none */
    uint32_t end;                /* +0x08 */
} StretchOwner;
_Static_assert(offsetof(StretchOwner, end) == 0x08, "StretchOwner layout");

static void stretch_owner_destruct(StretchOwner *o)
{
    o->vtable = VTABLE_2338D8;
    if (o->start) {
        uint32_t start = o->start, end = o->end;
        o->start = 0;
        o->end = 0;
        context_release(start, end - start);
    }
    o->vtable = VTABLE_23399C;
}

/* thiscall, (unused flag); eax = the object */
void globals_glue_stretch_owner_destruct(void)
{
    uint32_t self = g_ecx;
    stretch_owner_destruct(GUEST(StretchOwner, self));
    g_eax = self;
    guest_return(4);
}

int globals_writes_stretch_owner_destruct(GuestRange *out, int max)
{
    int n = globals_writes_context_range(out, max);
    return add_write_range(out, max, n, g_ecx, sizeof(StretchOwner));
}
