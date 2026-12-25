/*
 * The resource database: finding a named, typed resource in the loaded blocks,
 * and the damage table looked up through it.
 */
#include "types/resources.h"
#include "types/objects.h"
#include "types/lists.h"

/* 0x000DC6B0. Finds the resource (type, name) in the database's current set:
 * the set's probe table maps type ^ name to an entry, and the entry names its
 * block and offset. Returns the resource's address, or 0 when the pair is
 * unknown or its block is not loaded.
 * The caller's two argument slots are used as scratch (kept: the harness
 * compares them): the first ends up holding the key, the second the probe
 * result (an entry address or PROBE_NOT_FOUND). */
static uint32_t resource_find(const ResourceDatabase *db, uint32_t *type_slot, uint32_t *name_slot)
{
    const ResourceSet *set = GUEST(ResourceSet, db->sets_va[db->current_set]);
    const ResourceIndex *index = GUEST(ResourceIndex, set->index_va);
    uint32_t last;

    *type_slot ^= *name_slot;                          /* the key */
    *name_slot = probe_table_find(index->lookup_va, *type_slot);
    if (*name_slot == PROBE_NOT_FOUND)
        return 0;

    const KeyValuePair *hit = GUEST(KeyValuePair, *name_slot);
    const ResourceEntry *entry = GUEST(ResourceEntry, index->entries_va) + hit->value;
    if (!in_list4_be8((const List4BE8 *)db, entry->block, &last))
        return 0;
    return GUEST(ResourceBlock, index->blocks_va)[entry->block].base_va + entry->offset;
}

/* 0x000DB500 (the manager's vtable +0x10). Three resource types are answered
 * by the shared database while the manager's flag says so; everything else by
 * the current level's. */
static const uint32_t k_shared_types[] = { 0xDCC321D2u, 0x270248B1u, 0x1520E7AFu };   /* type CRCs */

static const ResourceDatabase *resource_manager_database(const ResourceManager *mgr, uint32_t type)
{
    if (mgr->flags & RESOURCE_MANAGER_SHARED_TYPES)
        for (unsigned i = 0; i < sizeof k_shared_types / sizeof k_shared_types[0]; i++)
            if (type == k_shared_types[i])
                return &mgr->shared;
    return GUEST(ResourceDatabase, mgr->level_va);
}

/* 0x000DB1E0 (the manager's vtable +0x1C). Finds the resource (type, name) in the
 * manager's other built-in database, the one at +0x1A18 in front of the shared one.
 * When the game uses that database is not known. The argument slots are scratch, as
 * in resource_find. */
typedef struct {
    uint8_t          unknown_0x0000[0x1A18];
    ResourceDatabase first;      /* +0x1A18 */
} ResourceManagerFirst;
_Static_assert(offsetof(ResourceManagerFirst, first) == 0x1A18, "ResourceManagerFirst.first");
_Static_assert(offsetof(ResourceManager, shared) - offsetof(ResourceManagerFirst, first) >= sizeof(ResourceDatabase),
               "the first database ends before the shared one");

static uint32_t resource_manager_find_first(const ResourceManagerFirst *mgr, uint32_t *type_slot,
                                            uint32_t *name_slot)
{
    return resource_find(&mgr->first, type_slot, name_slot);
}

/* ---- the damage table ---- */

/* A table of floats, `columns` wide, read row by row. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t columns;            /* +0x04 */
    float    values[];           /* +0x08 */
} FloatTable;
_Static_assert(offsetof(FloatTable, columns) == 0x04, "FloatTable.columns");
_Static_assert(offsetof(FloatTable, values) == 0x08, "FloatTable.values");

#define RESOURCE_MANAGER_HOLDER_VA 0x00250B6Cu        /* -> ResourceManagerHolder */
#define DAMAGE_TABLE_TYPE 0x4FE3EBD9u                  /* resource type and name CRCs of */
#define DAMAGE_TABLE_NAME 0x8F651465u                  /*   the damage multiplier table */

/* 0x000DAAF0: the resource manager. */
static uint32_t resource_manager_va(void)
{
    return GUEST(ResourceManagerHolder, GUEST_U32(RESOURCE_MANAGER_HOLDER_VA))->manager_va;
}

/* 0x0010F010. How much of a hit of kind `source` a target of class `target`
 * takes: the damage table's entry at row `source`, column `target`. The table
 * is fetched through the manager's virtual lookup each time. */
static float damage_multiplier(uint32_t target, uint32_t source, uint32_t *table_va)
{
    uint32_t mgr = resource_manager_va();
    uint32_t args[2] = { DAMAGE_TABLE_TYPE, DAMAGE_TABLE_NAME };
    const ResourceManagerVtable *vt = GUEST(ResourceManagerVtable, GUEST(ResourceManager, mgr)->vtable);
    *table_va = guest_call(vt->find, mgr, 0, 2, args);
    const FloatTable *t = GUEST(FloatTable, *table_va);
    return t->values[t->columns * source + target];
}

/* ---- lookups of one resource type ---- */

/* The resource (type, name) through the manager's virtual find. Every class of
 * manager installs 0x000DB500 (resource_manager_find) in that slot. */
static uint32_t find_by_type(uint32_t type, uint32_t name)
{
    uint32_t mgr = resource_manager_va();
    uint32_t vtable = GUEST(const ResourceManager, mgr)->vtable;
    uint32_t args[2] = { type, name };
    return guest_call(GUEST(const ResourceManagerVtable, vtable)->find, mgr, vtable, 2, args);
}

#define RESOURCE_TYPE_C1927C00 0xC1927C00u             /* type CRCs; the words are not known */
#define RESOURCE_TYPE_1520E7AF 0x1520E7AFu             /*   (one of the shared types above) */
#define ID_TABLE_TYPE 0xD0894AB3u                      /* resource type and name CRCs of */
#define ID_TABLE_NAME 0x59CE7BCBu                      /*   the table 0x00110570 reads */

/* 0x000954D0. The resource of type 0xC1927C00 with this name, or 0. */
static uint32_t find_resource_c1927c00(uint32_t name)
{
    return find_by_type(RESOURCE_TYPE_C1927C00, name);
}

/* 0x000D1870. The resource of type 0x1520E7AF with this name, or 0. */
static uint32_t find_resource_1520e7af(uint32_t name)
{
    return find_by_type(RESOURCE_TYPE_1520E7AF, name);
}

/* 0x00110570. What the id table (a resource holding a probe table) maps `id`
 * to; 0 when the id is not in it or the table is not loaded. */
static uint32_t id_table_lookup(uint32_t id)
{
    uint32_t table = find_by_type(ID_TABLE_TYPE, ID_TABLE_NAME);
    if (!table)
        return 0;
    uint32_t entry = probe_table_find(table, id);
    return entry == PROBE_NOT_FOUND ? 0 : GUEST(const KeyValuePair, entry)->value;
}

/* ---- glue ---- */

/* thiscall-like: the name in ecx; one saved register below the call; plain ret */
void resources_glue_find_c1927c00(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = find_resource_c1927c00(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ret 4; the caller's ecx is not used */
void resources_glue_find_1520e7af(void)
{
    g_eax = find_resource_1520e7af(guest_arg(0));
    guest_return(4);
}

/* ret 4; one local (the probe's result) below the call */
void resources_glue_id_table_lookup(void)
{
    uint32_t entry = g_esp, id = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = id_table_lookup(id);
    g_esp = entry;
    guest_return(4);
}

void resources_glue_find(void)
{
    g_eax = resource_find(GUEST(ResourceDatabase, g_ecx), GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

void resources_glue_manager_find(void)
{
    const ResourceManager *mgr = GUEST(ResourceManager, g_ecx);
    const ResourceDatabase *db = resource_manager_database(mgr, guest_arg(0));
    uint32_t db_va = db == &mgr->shared ? g_ecx + (uint32_t)offsetof(ResourceManager, shared) : mgr->level_va;
    g_eax = resource_find(GUEST(ResourceDatabase, db_va), GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

/* a tail jump into 0x000DC6B0 with ecx moved on to the database; ret 8 */
void resources_glue_manager_find_first(void)
{
    g_eax = resource_manager_find_first(GUEST(const ResourceManagerFirst, g_ecx),
                                        GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

void resources_glue_damage_multiplier(void)
{
    uint32_t table_va;
    float m = damage_multiplier(g_ecx, g_edx, &table_va);
    g_eax = table_va;                                  /* residue: the table */
    guest_return(0);
    guest_return_st0(m);
}

/* ---- writes ---- */

int resources_writes_arg_slots(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 8u);
}

/* The three lookups by type write nothing: the manager is the static object at
 * 0x0025B1D0 (0x0006B790 hands it to 0x000DAA90, the only store to the holder),
 * both manager vtables (0x0022B510, 0x00233B18) have resource_manager_find at
 * +0x10, and that routine stores only into its own argument slots, which here lie
 * below the caller's stack pointer. */
int resources_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* The resource 0x000D1870 will find for this name, worked out from guest memory alone (no
 * guest call, nothing stored): for the writes functions of routines that use what it
 * returns. Every manager's find is 0x000DB500, as said above. */
uint32_t resources_peek_1520e7af(uint32_t name);
uint32_t resources_peek_1520e7af(uint32_t name)
{
    const ResourceManager *mgr = GUEST(const ResourceManager, resource_manager_va());
    uint32_t type = RESOURCE_TYPE_1520E7AF;
    return resource_find(resource_manager_database(mgr, type), &type, &name);
}

/* 0x000AF860: the next resource of a numbered series ("name1", "name2", ...) that exists:
 * up to three numbers are tried, each moving the series' counter on by one. The id of
 * the numbered name goes through the id table (0x00110570). Returns what the table holds
 * for it, or 0 when none of the three is there. */
#define SERIES_FORMAT_VA     0x002305F4u   /* "%s%d" */
#define SERIES_NAME_SIZE     0x100u
#define SERIES_TRIES         3
#define FORMAT_INTO_VA       0x000D5410u   /* cdecl (out, size, format, ...) */
#define STRING_CRC_VA        0x000D54A0u   /* (string, starting value) in registers */
#define ID_TABLE_LOOKUP_VA   0x00110570u
#define ID_TABLE_OWNER_VA    0x0028677Cu   /* the global handed to the lookup as its object */

static uint32_t numbered_resource_next(uint32_t name_va, uint32_t *number, uint32_t buffer_va)
{
    uint32_t found = 0;
    for (int tries = SERIES_TRIES; tries > 0 && !found; tries--) {
        const uint32_t format[5] = { buffer_va, SERIES_NAME_SIZE, SERIES_FORMAT_VA, name_va, *number };
        guest_thiscall(FORMAT_INTO_VA, buffer_va, 5, format);
        ++*number;
        const uint32_t owner = GUEST_U32(ID_TABLE_OWNER_VA);
        const uint32_t id = guest_call(STRING_CRC_VA, buffer_va, 0, 0, NULL);
        found = guest_thiscall(ID_TABLE_LOOKUP_VA, owner, 1, &id);
    }
    return found;
}

/* the name in ecx, the counter's address in edx; plain ret. The name buffer is the
 * original's 0x100-byte frame, four saved registers below it. */
void resources_glue_numbered_resource_next(void)
{
    const uint32_t entry = g_esp;
    const uint32_t buffer = entry - SERIES_NAME_SIZE;
    g_esp = buffer - 0x10u;
    g_eax = numbered_resource_next(g_ecx, GUEST(uint32_t, g_edx), buffer);
    g_esp = entry;
    guest_return(0);
}

/* the counter; the formatting writes only the buffer, the crc and the lookup nothing */
int resources_writes_numbered_resource_next(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_edx, sizeof(uint32_t));
}

/* ------------------------------------------------- blocks in use
 *
 * Data that is not in memory for good comes in blocks, read from disc when something asks for
 * them. The cache keeps each block on the list of its state, the most recently used first. */
#define RESOURCE_OWNER_VA       0x000DAAF0u  /* () -> the resource manager */
#define RESOURCE_CACHE_VA       0x000DB270u  /* registers: manager -> its cache, or 0 */
#define HANDLE_BLOCK_VA         0x000DB8C0u  /* thiscall (handle) -> its BlockState */
#define BLOCK_DATABASE_VA       0x000DB1F0u  /* thiscall (block) -> the database it is in */
#define LEVEL_HAS_BLOCK_VA      0x000DB160u  /* thiscall (block number); al */
#define BLOCK_REQUEST_VA        0x000DE520u  /* thiscall (block): queue it to be read */
#define RESOURCE_TOUCH_VA       0x000DE840u

/* The block table starts with its count; a ResourceBlock counts that word as its own. */
typedef struct {
    uint8_t  unknown_0x00[0x12];
    uint16_t state;              /* +0x12  BLOCK_... */
    uint32_t base_va;            /* +0x14 */
    uint32_t used_at;            /* +0x18  the cache's clock */
    uint8_t  unknown_0x1C[0x0C];
} BlockState;
_Static_assert(offsetof(BlockState, state) == 0x12, "BlockState layout");
_Static_assert(offsetof(BlockState, used_at) == 0x18, "BlockState layout");
_Static_assert(sizeof(BlockState) == 0x28, "BlockState layout");
typedef struct { uint32_t count; BlockState blocks[1]; } BlockTable;

enum {
    BLOCK_LOADED     = 0x01,
    BLOCK_LIST       = 0x3E,                 /* which list it is on */
    BLOCK_ON_RECENT  = 0x02,
    BLOCK_ON_LEVEL   = 0x0E,
    BLOCK_LIST_CLEARED = 0x30,               /* what is cleared before BLOCK_ON_LEVEL is set */
};

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t manager;            /* +0x1C  ResourceManager * */
    uint8_t  unknown_0x20[8];
    uint32_t clock;              /* +0x28 */
    uint32_t waiters_told;       /* +0x2C */
    uint8_t  unknown_0x30[0x14];
    IntrusiveList recent;        /* +0x44  loaded, may be thrown out: last used first */
    IntrusiveList wanted;        /* +0x58  to be read */
    uint8_t  unknown_0x6C[0xA8 - 0x6C];
    IntrusiveList level;         /* +0xA8  loaded, and part of the current level */
} ResourceCache;
_Static_assert(offsetof(ResourceCache, clock) == 0x28, "ResourceCache layout");
_Static_assert(offsetof(ResourceCache, recent) == 0x44, "ResourceCache layout");
_Static_assert(offsetof(ResourceCache, wanted) == 0x58, "ResourceCache layout");
_Static_assert(offsetof(ResourceCache, level) == 0xA8, "ResourceCache layout");
_Static_assert(sizeof(ResourceCache) == 0xBC, "ResourceCache layout");

typedef struct { uint32_t vtable; } ResourceWaiter;
typedef struct { uint32_t data_ready; } ResourceWaiterClass;     /* thiscall (address) */

static uint32_t block_table_va(const ResourceDatabase *database)
{
    const ResourceSet *set = GUEST(const ResourceSet, database->sets_va[database->current_set]);
    return GUEST(const ResourceIndex, set->index_va)->blocks_va;
}

/* Whether a block is one of those loaded with the level. */
static bool block_of_level(uint32_t manager_va, uint32_t block_va)
{
    const uint32_t database = guest_thiscall(BLOCK_DATABASE_VA, manager_va, 1, &block_va);
    const uint32_t first = block_table_va(GUEST(const ResourceDatabase, database)) + (uint32_t)offsetof(BlockTable, blocks);
    const uint32_t number = (uint32_t)((int32_t)(block_va - first) / (int32_t)sizeof(BlockState));
    return (guest_thiscall(LEVEL_HAS_BLOCK_VA, manager_va, 1, &number) & 0xFFu) != 0;
}

/* Move to the front of the list of recently used blocks. */
static void recent_move_first(uint32_t list_va, uint32_t block_va)
{
    const uint32_t link = GUEST(const IntrusiveList, list_va)->link_offset + block_va;
    if (GUEST(const IntrusiveLink, link)->item && link != list_va)
        intrusive_unlink(list_va, block_va);
    intrusive_prepend(list_va, block_va);
}

/* A block in use: one of the level's goes on the level's list the first time; another is
 * stamped with the time, and becomes the most recently used. */
static void block_mark_used(ResourceCache *cache, uint32_t cache_va, uint32_t block_va)
{
    BlockState *block = GUEST(BlockState, block_va);
    if (!block_of_level(cache->manager, block_va)) {
        block->used_at = cache->clock;
        if ((block->state & BLOCK_LIST) == BLOCK_ON_RECENT)
            recent_move_first(cache_va + (uint32_t)offsetof(ResourceCache, recent), block_va);
    } else if ((block->state & BLOCK_LIST) != BLOCK_ON_LEVEL) {
        intrusive_prepend(cache_va + (uint32_t)offsetof(ResourceCache, level), block_va);
        block->state = (uint16_t)((block->state & ~BLOCK_LIST_CLEARED) | BLOCK_ON_LEVEL);
    }
}

/* 0x000DE840: something is about to use the data a handle names. Returns its address, or 0 when
 * its block has to be read first. A waiter given for the first time to a handle whose block is
 * already there is told the address at once, unless the block is one of the level's. */
static uint32_t resource_touch(uint32_t cache_va, uint32_t handle_va, uint32_t waiter_va)
{
    ResourceCache *cache = GUEST(ResourceCache, cache_va);
    ResourceHandle *handle = GUEST(ResourceHandle, handle_va);
    const uint32_t block_va = guest_thiscall(HANDLE_BLOCK_VA, cache->manager, 1, &handle_va);
    const BlockState *block = GUEST(const BlockState, block_va);

    if (waiter_va) {
        const bool tell = !handle->waiter && (block->state & BLOCK_LOADED);
        handle->waiter = waiter_va;
        if (tell && !block_of_level(cache->manager, block_va)) {
            const uint32_t data = block->base_va + handle->offset, waiter = handle->waiter;
            const uint32_t class_va = GUEST(const ResourceWaiter, waiter)->vtable;
            guest_thiscall(GUEST(const ResourceWaiterClass, class_va)->data_ready, waiter, 1, &data);
            cache->waiters_told++;
        }
    }
    if (!(block->state & BLOCK_LOADED)) {
        guest_thiscall(BLOCK_REQUEST_VA, cache_va, 1, &block_va);
        return 0;
    }
    block_mark_used(cache, cache_va, block_va);
    return block->base_va + handle->offset;
}

/* thiscall (handle, waiter or 0) */
void resources_glue_touch(void)
{
    const uint32_t entry = g_esp, cache = g_ecx, handle = guest_arg(0), waiter = guest_arg(1);
    g_esp = entry - 12u;
    g_eax = resource_touch(cache, handle, waiter);
    g_esp = entry;
    guest_return(8);
}

/* A waiter's virtual function may write anything: checked with DAH_READABLE=trace. */
int resources_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x0019FDD0: the same for a handle alone, with the current cache and no waiter. */
static void resource_touch_current(uint32_t handle_va)
{
    const uint32_t manager = guest_thiscall(RESOURCE_OWNER_VA, handle_va, 0, NULL);
    const uint32_t cache = guest_thiscall(RESOURCE_CACHE_VA, manager, 0, NULL);
    const uint32_t arguments[2] = { handle_va, 0 };
    guest_thiscall(RESOURCE_TOUCH_VA, cache, 2, arguments);
}

/* the handle in ecx; plain ret */
void resources_glue_touch_current(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    resource_touch_current(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* One list a block may join or move in: the list's own words, the links at both its ends, and
 * the block's link with its neighbours. */
static int block_list_ranges(GuestRange *out, int max, int n, uint32_t list_va, uint32_t block_va)
{
    const IntrusiveList *list = GUEST(const IntrusiveList, list_va);
    const uint32_t link_va = list->link_offset + block_va;
    const IntrusiveLink *link = GUEST(const IntrusiveLink, link_va);
    const uint32_t before_first = GUEST(const IntrusiveLink, list->next)->prev;

    n = add_write_range(out, max, n, list_va, sizeof(IntrusiveList));
    n = add_write_range(out, max, n, link_va, sizeof(IntrusiveLink));
    n = add_write_range(out, max, n, list->next, sizeof(IntrusiveLink));
    n = add_write_range(out, max, n, list->prev, sizeof(IntrusiveLink));
    n = add_write_range(out, max, n, before_first, sizeof(IntrusiveLink));
    if (!link->item)
        return n;
    n = add_write_range(out, max, n, link->next, sizeof(IntrusiveLink));
    return add_write_range(out, max, n, link->prev, sizeof(IntrusiveLink));
}

/* What 0x0019FDD0 writes for a handle: its block's state and time, and the lists its state can
 * lead to. The drawables in draw.c call it, so they add these to their own. */
int resources_touch_ranges(GuestRange *out, int max, int n, uint32_t handle_va)
{
    const ResourceManager *manager = GUEST(const ResourceManager, resource_manager_va());
    const ResourceHandle *handle = GUEST(const ResourceHandle, handle_va);
    const uint32_t cache_va = GUEST(const ResourceDatabase, manager->level_va)->cache_va;
    const uint32_t table = block_table_va(resource_manager_database(manager, handle->type));
    const uint32_t block_va = table + (uint32_t)offsetof(BlockTable, blocks) + handle->block * (uint32_t)sizeof(BlockState);

    n = add_write_range(out, max, n, block_va + (uint32_t)offsetof(BlockState, state),
                        (uint32_t)(offsetof(BlockState, unknown_0x1C) - offsetof(BlockState, state)));
    if (!(GUEST(const BlockState, block_va)->state & BLOCK_LOADED))
        return block_list_ranges(out, max, n, cache_va + (uint32_t)offsetof(ResourceCache, wanted), block_va);
    n = block_list_ranges(out, max, n, cache_va + (uint32_t)offsetof(ResourceCache, recent), block_va);
    return block_list_ranges(out, max, n, cache_va + (uint32_t)offsetof(ResourceCache, level), block_va);
}

int resources_writes_touch_current(GuestRange *out, int max) { return resources_touch_ranges(out, max, 0, g_ecx); }
