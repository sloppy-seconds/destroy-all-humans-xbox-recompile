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

/* 0x000DBAD0 (slot +0x00 of the vtable 0x00233BC4): take pages (0x000DBA60) from the end this source of
 * blocks takes from. Returns the record. */
#define PAGES_TAKE_VA 0x000DBA60u            /* (record out, bytes, from the bottom: a byte) */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x14];
    uint8_t  from_bottom;        /* +0x18 */
} PageSource;
_Static_assert(offsetof(PageSource, from_bottom) == 0x18, "PageSource layout");
typedef struct { uint32_t take, release; } PageSourceVtable;         /* +0x04  (record) */

static uint32_t source_take_pages(uint32_t source_va, uint32_t record_va, uint32_t bytes)
{
    const uint32_t arguments[3] = { record_va, bytes, GUEST(const PageSource, source_va)->from_bottom };
    guest_call(PAGES_TAKE_VA, source_va, bytes, 3, arguments);
    return record_va;
}

/* thiscall (record out, bytes); ret 8; one saved register; writes as globals_writes_context_take_pages,
 * whose first argument is the record too */
void globals_glue_source_take_pages(void)
{
    const uint32_t entry = g_esp, record = guest_arg(0), bytes = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = source_take_pages(g_ecx, record, bytes);
    g_esp = entry;
    guest_return(8);
}

/* 0x000DBB80: move a block to the other end of the range: take as many bytes there, copy what was asked
 * for (rounded up to 16) and give the old block back. The record is the new block's afterwards. What the
 * copying moves of the scratch stack's top is put back. */
#define SCRATCH_STACK_OBJECT_VA 0x00250AA4u
#define SCRATCH_STACK_TOP_VA    0x00250AACu
#define BLOCK_COPY_VA           0x000D83C0u  /* thiscall (to, from, bytes, 1) */
typedef struct { PageBlock old, taken; } BlockMoveFrame;             /* the original's locals */
_Static_assert(sizeof(BlockMoveFrame) == 0x20, "BlockMoveFrame size");

static void block_move_to_other_end(uint32_t source_va, uint32_t block_va, uint32_t frame_va)
{
    PageBlock *block = GUEST(PageBlock, block_va);
    const PageBlock old = *block;
    const uint32_t old_va = frame_va + (uint32_t)offsetof(BlockMoveFrame, old);
    const uint32_t taken_va = frame_va + (uint32_t)offsetof(BlockMoveFrame, taken);
    const uint32_t take[3] = { taken_va, old.taken_start - old.pages + old.taken,
                               (block_va & ~0xFFu) | (GUEST(const PageSource, source_va)->from_bottom == 0) };

    *GUEST(PageBlock, old_va) = old;
    *block = *GUEST(const PageBlock, guest_call(PAGES_TAKE_VA, source_va, take[2], 3, take));
    const uint32_t top = GUEST_U32(SCRATCH_STACK_TOP_VA);
    const uint32_t copy[4] = { block->pages, old.pages, (old.requested + 15u) & ~15u, 1 };
    guest_thiscall(BLOCK_COPY_VA, SCRATCH_STACK_OBJECT_VA, 4, copy);
    guest_thiscall(GUEST(const PageSourceVtable, GUEST_U32(source_va))->release, source_va, 1, &old_va);
    GUEST_U32(SCRATCH_STACK_TOP_VA) = top;
}

/* thiscall (record); ret 4; four saved registers under the locals; its callers (0x000DBC20, 0x000DC160)
 * use no result. The third argument of the take is a byte; those above it are the record address's (kept).
 * The size of what is copied is the block's, megabytes for a level's: small_writes_decline. */
void globals_glue_block_move_to_other_end(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(BlockMoveFrame), record = guest_arg(0);
    g_esp = frame - 16u;
    block_move_to_other_end(g_ecx, record, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x000DBC20: bring a block that has been read in to its place at the other end of the range. A packed one
 * (its header gives two sizes) is unpacked there and its old pages given back; one that is not packed is
 * moved as it is. The record is the new block's afterwards. */
#define BLOCK_MOVE_VA          0x000DBB80u   /* thiscall (record) */
#define UNPACK_BEGIN_VA        0x0019EC60u   /* thiscall (packed data) -> the unpacker; reads the sizes */
#define UNPACK_INTO_VA         0x0019EDC0u   /* thiscall (where to) */
#define UNPACK_END_VA          0x0019ED90u   /* thiscall () */
enum { BLOCK_SIZE_SHIFT = 3 };
typedef struct { uint32_t size_and_flags, unknown_0x04, stored_size; } LoadedBlockHeader;   /* +0x00, +0x08 */
typedef struct { uint32_t packed, into, bytes, packed_bytes, own_room; } Unpacker;          /* +0x08 bytes */
typedef struct { PageBlock old, taken; Unpacker unpacker; } BlockUnpackFrame;               /* the original's locals */
_Static_assert(offsetof(LoadedBlockHeader, stored_size) == 0x08, "LoadedBlockHeader layout");
_Static_assert(offsetof(BlockUnpackFrame, unpacker) == 0x20, "BlockUnpackFrame layout");
_Static_assert(sizeof(BlockUnpackFrame) == 0x34, "BlockUnpackFrame size");

static bool loaded_block_is_packed(const LoadedBlockHeader *header)
{
    return header->size_and_flags >> BLOCK_SIZE_SHIFT != header->stored_size;
}

static void block_unpack_to_other_end(uint32_t source_va, uint32_t block_va, uint32_t frame_va)
{
    BlockUnpackFrame *frame = GUEST(BlockUnpackFrame, frame_va);
    PageBlock *block = GUEST(PageBlock, block_va);
    const uint32_t unpacker = frame_va + (uint32_t)offsetof(BlockUnpackFrame, unpacker);
    const uint32_t old = frame_va + (uint32_t)offsetof(BlockUnpackFrame, old);

    frame->old = *block;
    const uint32_t begun = guest_thiscall(UNPACK_BEGIN_VA, unpacker, 1, &frame->old.pages);
    const uint32_t take[3] = { frame_va + (uint32_t)offsetof(BlockUnpackFrame, taken), frame->unpacker.bytes,
                               (begun & ~0xFFu) | (GUEST(const PageSource, source_va)->from_bottom == 0) };
    *block = *GUEST(const PageBlock, guest_call(PAGES_TAKE_VA, 0, 0, 3, take));
    guest_thiscall(UNPACK_INTO_VA, unpacker, 1, &block->pages);
    guest_thiscall(GUEST(const PageSourceVtable, GUEST_U32(source_va))->release, source_va, 1, &old);
    guest_thiscall(UNPACK_END_VA, unpacker, 0, NULL);
}

/* thiscall (header, record, a third that is not read); ret 12; no result; under the locals one saved
 * register, or two for a packed block. The third argument of the take is a byte (see above). Whole blocks
 * are written: small_writes_decline. */
void globals_glue_loaded_block_place(void)
{
    const uint32_t entry = g_esp, self = g_ecx, header = guest_arg(0), record = guest_arg(1);
    const uint32_t frame = entry - (uint32_t)sizeof(BlockUnpackFrame);
    if (loaded_block_is_packed(GUEST(const LoadedBlockHeader, header))) {
        g_esp = frame - 8u;
        block_unpack_to_other_end(self, record, frame);
    } else {
        g_esp = frame - 4u;
        guest_thiscall(BLOCK_MOVE_VA, self, 1, &record);
    }
    g_esp = entry;
    guest_return(12);
}

/* ------------------------------------------------ reading a package of blocks
 *
 * A source of blocks (vtable 0x00233BC4, resources.h: ResourceDatabase) goes through stages. In them it takes
 * room for a block and asks the file thread for it; once all are in, it sets itself up (0x000DC160). */
#define ENTRY_NOT_FOUND       0xA00FA00Fu
#define PACKAGE_FIND_VA       0x0019E6E0u    /* thiscall on a table: (out, key's address) */
#define PACKAGE_PATH_VA       0x000DC0F0u    /* registers eax: the package, ebx: where to; (name); ret 4 */
#define FILE_ASK_OPEN_VA      0x000DD4A0u    /* thiscall on the file thread: (path, who is told, what) -> al */
#define FILE_ASK_READ_VA      0x000DD540u    /* thiscall on the file thread: (file, to, room, place, bytes, who is told, what) -> al */
#define FILE_IS_BLOCKS        0x08000000u    /* with a block's number: what is told when it is open */
typedef struct {
    uint32_t size_and_flags;     /* +0x00  size << 3; the low three bits: which of the package's files */
    uint32_t place;              /* +0x04  in that file */
    uint32_t stored_size;        /* +0x08 */
    uint8_t  unknown_0x0C[0x1C];
} BlockHeader40;
_Static_assert(sizeof(BlockHeader40) == 0x28, "BlockHeader40 size");
_Static_assert(offsetof(BlockHeader40, stored_size) == offsetof(LoadedBlockHeader, stored_size), "BlockHeader40 layout");
typedef struct { uint32_t count; BlockHeader40 header[]; } BlockHeaderTable;
typedef struct {
    uint32_t unknown_0x00;
    uint32_t files;              /* +0x04  PackageFiles * */
    uint32_t blocks;             /* +0x08  BlockHeaderTable * */
    uint8_t  unknown_0x0C[8];
    uint32_t by_name;            /* +0x14  a probe table: name -> { key, block number } */
} PackageIndex;
_Static_assert(offsetof(PackageIndex, by_name) == 0x14, "PackageIndex layout");
enum { PACKAGE_FILE_BITS = 7, PACKAGE_NAME_BYTES = 0x104 };
typedef struct { uint32_t unknown_0x00; char name[][PACKAGE_NAME_BYTES]; } PackageFiles;
typedef struct { uint32_t key, block; } PackageNameEntry;
typedef struct { uint8_t unknown_0x000[0x240]; uint32_t index; } OpenPackage;              /* +0x240  PackageIndex * */

/* the source's own fields */
typedef struct {
    uint32_t vtable;             /* PageSourceVtable * */
    uint32_t opened_told;        /* +0x04  the interface told when a file is open */
    uint32_t read_told;          /* +0x08  and when a read has ended */
    uint32_t file_thread;        /* +0x0C */
    uint8_t  unknown_0x10[8];
    uint8_t  from_bottom;        /* +0x18 */
    uint8_t  unknown_0x19[3];
    uint32_t heap_grows_by;      /* +0x1C */
    uint8_t  unknown_0x20[0x10];
    PageBlock block_a, block_b, block_c;         /* +0x30, +0x40, +0x50 */
    int32_t  number_a, number_b, number_c;       /* +0x60  each one's number in the package */
    uint8_t  heap[0x9C];         /* +0x6C */
    uint32_t heap_used;          /* +0x108  = &heap */
    uint8_t  script_memory[0x248];               /* +0x10C */
    uint32_t script_memory_used;                 /* +0x354  = &script_memory */
    uint32_t script_memory_block;                /* +0x358 */
    uint8_t  fixed_heap[0x94];   /* +0x35C */
    uint32_t fixed_heap_used;    /* +0x3F0  = &fixed_heap */
    uint32_t fixed_heap_block;   /* +0x3F4 */
    uint8_t  cache[0xBC];        /* +0x3F8 */
    uint32_t cache_used;         /* +0x4B4  = &cache, or 0 */
    PageBlock cache_pages;       /* +0x4B8 */
    uint8_t  cache_parameters[0x30];             /* +0x4C8 */
    uint32_t level_name;         /* +0x4F8  a CRC */
    PageBlock block_d;           /* +0x4FC */
    uint8_t  unknown_0x50C[0xB9C - 0x50C];
    uint32_t package;            /* +0xB9C  OpenPackage * */
    uint8_t  unknown_0xBA0[0xBF8 - 0xBA0];
    uint32_t script;             /* +0xBF8  the level's script state */
} BlockSource;
_Static_assert(offsetof(BlockSource, from_bottom) == offsetof(PageSource, from_bottom), "BlockSource layout");
_Static_assert(offsetof(BlockSource, block_a) == 0x30, "BlockSource layout");
_Static_assert(offsetof(BlockSource, number_a) == 0x60, "BlockSource layout");
_Static_assert(offsetof(BlockSource, heap) == 0x6C, "BlockSource layout");
_Static_assert(offsetof(BlockSource, script_memory_used) == 0x354, "BlockSource layout");
_Static_assert(offsetof(BlockSource, fixed_heap_used) == 0x3F0, "BlockSource layout");
_Static_assert(offsetof(BlockSource, cache_used) == 0x4B4, "BlockSource layout");
_Static_assert(offsetof(BlockSource, cache_parameters) == 0x4C8, "BlockSource layout");
_Static_assert(offsetof(BlockSource, block_d) == 0x4FC, "BlockSource layout");
_Static_assert(offsetof(BlockSource, package) == 0xB9C, "BlockSource layout");
_Static_assert(offsetof(BlockSource, script) == 0xBF8, "BlockSource layout");

static const PackageIndex *source_package_index(const BlockSource *source)
{
    return GUEST(const PackageIndex, GUEST(const OpenPackage, source->package)->index);
}
static uint32_t package_header_va(const PackageIndex *index, int32_t number)
{
    return index->blocks + (uint32_t)offsetof(BlockHeaderTable, header) + (uint32_t)number * (uint32_t)sizeof(BlockHeader40);
}
static uint32_t source_take(uint32_t source_va, uint32_t record_va, uint32_t bytes)
{
    const uint32_t arguments[2] = { record_va, bytes };
    return guest_thiscall(GUEST(const PageSourceVtable, GUEST_U32(source_va))->take, source_va, 2, arguments);
}
static void source_release(uint32_t source_va, uint32_t record_va)
{
    guest_thiscall(GUEST(const PageSourceVtable, GUEST_U32(source_va))->release, source_va, 1, &record_va);
}

/* 0x000DC780: open the file a block is in, found by the block's name; its number goes to `number_out`. False
 * when the package has no such block, or the file thread no room for the question.
 * This part: the name of that file, or 0. */
static uint32_t source_block_find(const BlockSource *source, uint32_t name_slot, uint32_t found_va, uint32_t number_out)
{
    const PackageIndex *index = source_package_index(source);
    const uint32_t find[2] = { found_va, name_slot };
    guest_thiscall(PACKAGE_FIND_VA, index->by_name, 2, find);
    const uint32_t found = GUEST_U32(found_va);
    if (found == ENTRY_NOT_FOUND)
        return 0;
    const uint32_t number = GUEST(const PackageNameEntry, found)->block;
    GUEST_U32(number_out) = number;
    const BlockHeader40 *header = GUEST(const BlockHeader40, package_header_va(index, (int32_t)number));
    return index->files + (uint32_t)offsetof(PackageFiles, name)
           + (header->size_and_flags & PACKAGE_FILE_BITS) * PACKAGE_NAME_BYTES;
}

static void glue_package_path_build(uint32_t package, uint32_t path, uint32_t name)
{
    const uint32_t ebx = g_ebx;
    g_eax = package;
    g_ebx = path;
    guest_call(PACKAGE_PATH_VA, 0, 0, 1, &name);
    g_ebx = ebx;
}

/* `frame_va`: the entry found, then the path. False when there is no such block; else
 * `answer` gets the file thread's, a byte. */
typedef struct { uint32_t found; char path[PACKAGE_NAME_BYTES]; } BlockOpenFrame;
static bool source_block_open(uint32_t source_va, uint32_t name_slot, uint32_t number_out, uint32_t frame_va,
                              uint32_t *answer)
{
    const BlockSource *source = GUEST(const BlockSource, source_va);
    const uint32_t name = source_block_find(source, name_slot, frame_va + (uint32_t)offsetof(BlockOpenFrame, found), number_out);
    const uint32_t path = frame_va + (uint32_t)offsetof(BlockOpenFrame, path);
    if (!name)
        return false;
    *GUEST(char, path) = 0;
    glue_package_path_build(source->package, path, name);
    const uint32_t ask[3] = { path, source_va + (uint32_t)offsetof(BlockSource, opened_told), GUEST_U32(number_out) + FILE_IS_BLOCKS };
    *answer = guest_thiscall(FILE_ASK_OPEN_VA, source->file_thread, 3, ask);
    return true;
}

/* thiscall (name: a CRC, where its number goes); ret 8; al. The locals above two saved registers, four from
 * the path on. The file thread is woken: small_writes_decline. */
void globals_glue_source_block_open(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(BlockOpenFrame);
    uint32_t answer = 0;
    g_esp = frame - 0x10u;
    const bool asked = source_block_open(g_ecx, entry + 4u, GUEST_U32(entry + 8u), frame, &answer);
    g_esp = entry;
    g_eax = asked ? answer : 0;
    guest_return(8);
}

/* 0x000DC830: take room for a block as it is stored and ask for it to be read in. */
static uint32_t source_block_read(uint32_t source_va, const uint32_t *arguments, uint32_t taken_va)
{
    const BlockSource *source = GUEST(const BlockSource, source_va);
    const int32_t number = (int32_t)arguments[0];
    const uint32_t file = arguments[1], what = arguments[2], block_out = arguments[3];
    const BlockHeader40 *header = GUEST(const BlockHeader40, package_header_va(source_package_index(source), number));
    const uint32_t place = header->place, bytes = header->size_and_flags >> BLOCK_SIZE_SHIFT;
    PageBlock *block = GUEST(PageBlock, block_out);
    *block = *GUEST(const PageBlock, source_take(source_va, taken_va, bytes));
    const uint32_t ask[7] = { file, block->pages, block->taken + block->taken_start - block->pages, place, bytes,
                              source_va + (uint32_t)offsetof(BlockSource, read_told), what };
    return guest_thiscall(FILE_ASK_READ_VA, source->file_thread, 7, ask);
}

/* thiscall (number, file, what is told when it is in, record out); ret 16; al, over what the callee left; the
 * record is taken into a local above four saved registers. small_writes_decline, as above. */
void globals_glue_source_block_read(void)
{
    const uint32_t entry = g_esp, taken = entry - (uint32_t)sizeof(PageBlock);
    g_esp = taken - 0x10u;
    g_eax = source_block_read(g_ecx, GUEST(const uint32_t, entry + 4u), taken);
    g_esp = entry;
    guest_return(16);
}

/* 0x000DC160: every block a source needs at the start has come in: put them where they stay, and set up what
 * the level works with: a heap for its scripts, a heap of fixed size, the pages and the cache for the blocks
 * read later, its own heap, and its script state, which is then told to load. */
#define LOADED_BLOCK_PLACE_VA  0x000DBC20u   /* thiscall (header, record, not read) */
#define PACKAGE_HOLD_VA        0x0019EBC0u   /* all five thiscall on the package's reader: (number, record): the block is there */
#define PACKAGE_DROP_VA        0x0019EB90u   /* (number, record): and is not any more */
#define PACKAGE_FIX_UP_VA      0x0019EC10u   /* (number) */
enum { PACKAGE_READER = 0x104 };             /* the reader's place in the package */
#define SETTINGS_KIND          0x621DF124u
#define SETTINGS_NAME          0x5071F52Cu   /* "driver" */
#define LOADED_WITH_LEVEL_KIND 0x4C239616u
#define TITLE_SCRIPTS_START    0x149B61E5u   /* what the title's method is told */
#define IGNITION_VA            0x00233BDCu   /* "ignition" */
#define TITLE_OBJECT_VA        0x000DAAF0u   /* () */
#define MEMORY_TAKE_END_VA     0x000D81B0u   /* registers: bytes, from the bottom (a byte) */
#define SCRIPT_MEMORY_MAKE_VA  0x00139930u   /* thiscall () */
#define SCRIPT_MEMORY_GIVE_VA  0x00139980u   /* thiscall (start, end) */
#define SCRIPT_MEMORY_SET_VA   0x00138D30u   /* register: the one in use */
#define FIXED_HEAP_MAKE_VA     0x000DA360u   /* thiscall () */
#define FIXED_HEAP_GIVE_VA     0x000DA3A0u   /* thiscall (start, end) */
#define CACHE_MAKE_VA          0x000DDE30u   /* thiscall (title, page, start, bytes, bits, bytes of them, parameters) */
#define CACHE_FILL_VA          0x000DE580u   /* thiscall (which blocks, their data) */
#define HEAP_MAKE_VA           0x000D98A0u   /* thiscall (first size, from the bottom, grows by) */
#define ALLOCATOR_PUSH_VA      0x000D8120u   /* register: the allocator */
#define SCRIPT_STATE_MAKE_VA   0x00139690u   /* register: stack size -> the state */
#define SCRIPT_MEMORY_STATE_VA 0x00139960u   /* thiscall (state) */
#define SCRIPT_RUN_CODE_VA     0x00139250u   /* thiscall (code, bytes, name) */
#define SCRIPT_MEMORY_CLEAN_VA 0x00139A70u   /* thiscall () */
enum { SCRIPT_STACK_VALUES = 0x400, CACHE_PAGE_BYTES = 0x800, KILOBYTE = 1024 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t find;               /* +0x10  (kind, name) */
    uint8_t  unknown_0x14[0x24];
    uint32_t tell;               /* +0x38  (what, 0) */
    uint8_t  unknown_0x3C[0x0C];
    uint32_t find_script;        /* +0x48  (name, where its length goes) */
} LoadingTitleMethods;
_Static_assert(offsetof(LoadingTitleMethods, tell) == 0x38, "LoadingTitleMethods layout");
_Static_assert(offsetof(LoadingTitleMethods, find_script) == 0x48, "LoadingTitleMethods layout");
typedef struct { int32_t cache, fixed_heap, scripts; } MemorySettings;       /* kilobytes; 0: as below */
typedef struct {
    uint32_t  code_bytes, reader;
    PageBlock old, taken;        /* +0x08, +0x18 */
    Unpacker  unpacker;          /* +0x28 */
} SourceSetUpFrame;              /* the original's locals from its second word on */
_Static_assert(sizeof(SourceSetUpFrame) == 0x3C, "SourceSetUpFrame size");
#define SET_UP_FRAME(field) (frame_va + (uint32_t)offsetof(SourceSetUpFrame, field))
#define SOURCE_FIELD(field) (source_va + (uint32_t)offsetof(BlockSource, field))

static const LoadingTitleMethods *loading_title_methods(uint32_t title)
{
    return GUEST(const LoadingTitleMethods, GUEST_U32(title));
}

static void source_tell_reader(uint32_t routine, uint32_t reader, int32_t number, uint32_t record)
{
    const uint32_t arguments[2] = { (uint32_t)number, record };
    guest_thiscall(routine, reader, 2, arguments);
}

static bool header_is_packed(uint32_t header)
{
    return loaded_block_is_packed(GUEST(const LoadedBlockHeader, header));
}

/* unpack a block into new pages at the end this source takes from (block_unpack_to_other_end above goes to
 * the other end) and give the old ones back */
static void source_unpack(uint32_t source_va, uint32_t block_va, uint32_t frame_va)
{
    SourceSetUpFrame *frame = GUEST(SourceSetUpFrame, frame_va);
    PageBlock *block = GUEST(PageBlock, block_va);
    frame->old = *block;
    guest_thiscall(UNPACK_BEGIN_VA, SET_UP_FRAME(unpacker), 1, &frame->old.pages);
    *block = *GUEST(const PageBlock, source_take(source_va, SET_UP_FRAME(taken), frame->unpacker.bytes));
    guest_thiscall(UNPACK_INTO_VA, SET_UP_FRAME(unpacker), 1, &block->pages);
    source_release(source_va, SET_UP_FRAME(old));
    guest_thiscall(UNPACK_END_VA, SET_UP_FRAME(unpacker), 0, NULL);
}

static void source_place_blocks(uint32_t source_va, uint32_t frame_va)
{
    const BlockSource *source = GUEST(const BlockSource, source_va);
    const uint32_t reader = source->package + PACKAGE_READER;
    const PackageIndex *index = source_package_index(source);
    const uint32_t blocks = index->blocks;
    const uint32_t record_a = SOURCE_FIELD(block_a), record_b = SOURCE_FIELD(block_b);
    const uint32_t record_c = SOURCE_FIELD(block_c), record_d = SOURCE_FIELD(block_d);

    if (source->block_c.pages) {
        const uint32_t place[3] = { package_header_va(index, source->number_c), record_c, 0 };
        guest_thiscall(LOADED_BLOCK_PLACE_VA, source_va, 3, place);
        source_tell_reader(PACKAGE_HOLD_VA, reader, source->number_c, record_c);
    }
    if (source->block_d.pages)
        guest_thiscall(BLOCK_MOVE_VA, source_va, 1, &record_d);
    if (source->block_b.pages) {
        const uint32_t place[3] = { blocks + (uint32_t)offsetof(BlockHeaderTable, header)
                                    + (uint32_t)source->number_b * (uint32_t)sizeof(BlockHeader40), record_b, 0 };
        guest_thiscall(LOADED_BLOCK_PLACE_VA, source_va, 3, place);
        source_tell_reader(PACKAGE_HOLD_VA, reader, source->number_b, record_b);
    }
    const uint32_t header_a = blocks + (uint32_t)offsetof(BlockHeaderTable, header)
                              + (uint32_t)source->number_a * (uint32_t)sizeof(BlockHeader40);
    if (source->block_a.pages && header_is_packed(header_a))
        guest_thiscall(BLOCK_MOVE_VA, source_va, 1, &record_a);
    if (source->block_a.pages) {
        if (header_is_packed(header_a))
            source_unpack(source_va, record_a, frame_va);
        source_tell_reader(PACKAGE_HOLD_VA, reader, source->number_a, record_a);
    }
    if (source->block_b.pages) {
        guest_thiscall(PACKAGE_FIX_UP_VA, reader, 1, (const uint32_t *)&source->number_a);
        source_tell_reader(PACKAGE_DROP_VA, reader, source->number_b, record_b);
        source_release(source_va, record_b);
    } else if (source->number_b < 0) {
        guest_thiscall(PACKAGE_FIX_UP_VA, reader, 1, (const uint32_t *)&source->number_a);
    }
}

/* how much memory for what: the level's settings where they say, else 6 MB, 1380 KB and 1 MB; in bytes */
static MemorySettings source_memory_settings(uint32_t title)
{
    static const uint32_t wanted[2] = { SETTINGS_KIND, SETTINGS_NAME };
    MemorySettings bytes = { 6144 * KILOBYTE, 1380 * KILOBYTE, 1024 * KILOBYTE };
    const uint32_t found = guest_thiscall(loading_title_methods(title)->find, title, 2, wanted);
    if (found) {
        const MemorySettings *settings = GUEST(const MemorySettings, found);
        if (settings->cache > 0)
            bytes.cache = (int32_t)((uint32_t)settings->cache * KILOBYTE);
        if (settings->fixed_heap > 0)
            bytes.fixed_heap = (int32_t)((uint32_t)settings->fixed_heap * KILOBYTE);
        if (settings->scripts > 0)
            bytes.scripts = (int32_t)((uint32_t)settings->scripts * KILOBYTE);
    }
    return bytes;
}

static void source_make_heaps(BlockSource *source, uint32_t source_va, uint32_t scripts, uint32_t fixed)
{
    source->script_memory_block = guest_call(MEMORY_TAKE_END_VA, scripts, source->from_bottom, 0, NULL);
    guest_thiscall(SCRIPT_MEMORY_MAKE_VA, SOURCE_FIELD(script_memory), 0, NULL);
    const uint32_t script_range[2] = { source->script_memory_block, source->script_memory_block + scripts };
    guest_thiscall(SCRIPT_MEMORY_GIVE_VA, source->script_memory_used, 2, script_range);
    guest_thiscall(SCRIPT_MEMORY_SET_VA, source->script_memory_used, 0, NULL);

    source->fixed_heap_block = guest_call(MEMORY_TAKE_END_VA, fixed, source->from_bottom, 0, NULL);
    guest_thiscall(FIXED_HEAP_MAKE_VA, SOURCE_FIELD(fixed_heap), 0, NULL);
    const uint32_t fixed_range[2] = { source->fixed_heap_block, source->fixed_heap_block + fixed };
    guest_thiscall(FIXED_HEAP_GIVE_VA, source->fixed_heap_used, 2, fixed_range);
}

/* the cache's pages, the first of which says which of the others are taken; and the blocks that came with
 * the level go into it at once */
static void source_make_cache(BlockSource *source, uint32_t source_va, uint32_t title, uint32_t bytes, uint32_t frame_va)
{
    source->cache_pages = *GUEST(const PageBlock, source_take(source_va, SET_UP_FRAME(taken), bytes));
    if (source->cache_used) {
        const uint32_t pages = source->cache_pages.pages;
        const uint32_t make[7] = { title, CACHE_PAGE_BYTES, pages + CACHE_PAGE_BYTES, bytes - CACHE_PAGE_BYTES,
                                   pages, CACHE_PAGE_BYTES, SOURCE_FIELD(cache_parameters) };
        guest_thiscall(CACHE_MAKE_VA, source->cache_used, 7, make);
    }
    if (source->block_d.pages) {
        const uint32_t store = guest_call(TITLE_OBJECT_VA, 0, 0, 0, NULL);
        const uint32_t wanted[2] = { LOADED_WITH_LEVEL_KIND, source->level_name };
        const uint32_t which = guest_thiscall(loading_title_methods(store)->find, store, 2, wanted);
        if (which) {
            const uint32_t fill[2] = { which, source->block_d.pages };
            guest_thiscall(CACHE_FILL_VA, source->cache_used, 2, fill);
        }
        source_release(source_va, SOURCE_FIELD(block_d));
    }
}

static void source_start_scripts(BlockSource *source, uint32_t source_va, uint32_t title, uint32_t frame_va)
{
    static const uint32_t start[2] = { TITLE_SCRIPTS_START, 0 };
    const uint32_t heap[3] = { 0, source->from_bottom, source->heap_grows_by };
    guest_thiscall(HEAP_MAKE_VA, SOURCE_FIELD(heap), 3, heap);
    guest_call(ALLOCATOR_PUSH_VA, source->heap_used, 0, 0, NULL);
    const uint32_t script = guest_call(SCRIPT_STATE_MAKE_VA, SCRIPT_STACK_VALUES, 0, 0, NULL);
    const uint32_t memory = source->script_memory_used;
    source->script = script;
    guest_thiscall(SCRIPT_MEMORY_STATE_VA, memory, 1, &script);
    guest_thiscall(loading_title_methods(title)->tell, title, 2, start);

    const uint32_t find[2] = { IGNITION_VA, SET_UP_FRAME(code_bytes) };
    const uint32_t code = guest_thiscall(loading_title_methods(title)->find_script, title, 2, find);
    if (code) {
        const uint32_t run[3] = { code, GUEST(const SourceSetUpFrame, frame_va)->code_bytes, IGNITION_VA };
        guest_thiscall(SCRIPT_RUN_CODE_VA, source->script, 3, run);
    }
}

static void source_set_up(uint32_t source_va, uint32_t title, uint32_t frame_va)
{
    BlockSource *source = GUEST(BlockSource, source_va);
    const uint32_t reader = source->package + PACKAGE_READER;

    source_place_blocks(source_va, frame_va);
    const MemorySettings bytes = source_memory_settings(title);
    source_make_heaps(source, source_va, (uint32_t)bytes.scripts, (uint32_t)bytes.fixed_heap);
    source_make_cache(source, source_va, title, (uint32_t)bytes.cache, frame_va);
    source_start_scripts(source, source_va, title, frame_va);
    if (source->block_c.pages) {
        source_tell_reader(PACKAGE_DROP_VA, reader, source->number_c, SOURCE_FIELD(block_c));
        source_release(source_va, SOURCE_FIELD(block_c));
    }
    guest_thiscall(SCRIPT_MEMORY_CLEAN_VA, source->script_memory_used, 0, NULL);
}

/* thiscall (title object); ret 4; 0x40 bytes of locals above four saved registers; 0x000DAFE0 reads no
 * result. Whole blocks, a script state and heaps are written: small_writes_decline. */
void globals_glue_source_set_up(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(SourceSetUpFrame), title = guest_arg(0);
    g_esp = entry - 0x50u;
    source_set_up(g_ecx, title, frame);
    g_esp = entry;
    guest_return(4);
}
