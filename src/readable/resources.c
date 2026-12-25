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

/* 0x001105F0. The resource of this name among four types, asked for in turn, or 0. What the types
 * hold is not said here; 0x9805A0A6 is asked last. */
static uint32_t find_resource_of_four_types(uint32_t name)
{
    static const uint32_t k_types[] = { 0x6FC132F2u, 0x7C6FF505u, 0x2C84BEFFu, 0x9805A0A6u };   /* type CRCs */
    uint32_t found = 0;
    for (size_t i = 0; !found && i < sizeof k_types / sizeof k_types[0]; i++)
        found = find_by_type(k_types[i], name);
    return found;
}

/* thiscall in form (ecx is not used), (name); ret 4; two saved registers */
void resources_glue_find_resource_of_four_types(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = find_resource_of_four_types(name);
    g_esp = entry;
    guest_return(4);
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

/* ------------------------------------------------- objects made from resources
 *
 * The object at *0x00250EF8 turns resources (materials, models, animations...) into the objects
 * that use them. A resource starts with its type; a table gives the routine that makes an empty
 * object for each type. A second table remembers what has been made of each resource already, so
 * that it is made once and counted; a third does the same for objects that are copies. */
#define RESOURCE_HASH_FIND_VA    0x0010E290u /* thiscall (entry out, key *) */
#define RESOURCE_HASH_INSERT_VA  0x00110270u /* thiscall (entry out, key *, value) */
#define RESOURCE_ALLOCATE_VA     0x0006B6F0u /* (bytes) */
#define RESOURCE_HASH_NOT_FOUND  0xA00FA00Fu

typedef struct { uint32_t words[4]; } MakerTable;
typedef struct {
    MakerTable makers;           /* +0x00  type -> routine () */
    MakerTable made;             /* +0x10  resource -> MadeObject * */
    MakerTable unknown_0x20;
    MakerTable copies;           /* +0x30  object -> CopyRecord * */
} ObjectMaker;
_Static_assert(offsetof(ObjectMaker, copies) == 0x30, "ObjectMaker layout");
typedef struct { uint32_t type, name; } MadeFrom;            /* the start of a resource */
typedef struct { uint32_t vtable, name; } MadeThing;
typedef struct {
    uint32_t object;             /* +0x00 */
    uint32_t resource;           /* +0x04 */
    uint16_t uses;               /* +0x08 */
    uint16_t unknown_0x0A;
} MadeObject;
_Static_assert(sizeof(MadeObject) == 12, "MadeObject size");
typedef struct {
    uint32_t vtable;
    uint32_t object;             /* +0x04 */
    uint16_t uses;               /* +0x08 */
} CopyRecord;
typedef struct { uint32_t unknown_0x00, load; } MadeThingClass;      /* +0x04  (resource) */
typedef struct { uint32_t unknown_0x00, copy; } CopyRecordClass;     /* +0x04  (); a new CopyRecord */
typedef struct { uint32_t unknown_0x00[3], copy; } StateClass;       /* +0x0C  () */

/* The original's scratch: its two argument slots, for keys and what the tables answer. */
typedef struct { uint32_t first, second; } MakerSlots;

/* 0x000E3430: the object made of a resource, with one more use. *found says whether it was there;
 * when it was not it is made here, still empty, and the caller has it load the resource. A type
 * no routine is known for is not tested for (kept), nor is a failed allocation of the record. */
static uint32_t resource_object_share(uint32_t maker_va, uint32_t resource_va, uint32_t found_va, uint32_t slots_va,
                                      uint32_t answer_va)
{
    const uint32_t made_va = maker_va + (uint32_t)offsetof(ObjectMaker, made), bytes = sizeof(MadeObject);
    const uint32_t first_va = slots_va, second_va = slots_va + (uint32_t)offsetof(MakerSlots, second);
    const uint32_t find_made[2] = { answer_va, first_va }, find_maker[2] = { first_va, second_va };
    MakerSlots *slots = GUEST(MakerSlots, slots_va);
    uint32_t object, record;

    if (!resource_va)
        return 0;
    slots->first = resource_va;
    guest_thiscall(RESOURCE_HASH_FIND_VA, made_va, 2, find_made);
    const uint32_t hit = GUEST_U32(answer_va);
    *GUEST(uint8_t, found_va) = hit != RESOURCE_HASH_NOT_FOUND;
    if (hit != RESOURCE_HASH_NOT_FOUND) {
        MadeObject *made = GUEST(MadeObject, GUEST(const KeyValuePair, hit)->value);
        made->uses++;
        return made->object;
    }
    slots->second = GUEST(const MadeFrom, resource_va)->type;
    guest_thiscall(RESOURCE_HASH_FIND_VA, maker_va, 2, find_maker);
    object = guest_thiscall(GUEST(const KeyValuePair, slots->first)->value, 0, 0, NULL);
    if (!object)
        return 0;
    GUEST(MadeThing, object)->name = GUEST(const MadeFrom, resource_va)->name;
    record = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    if (record) {
        GUEST(MadeObject, record)->resource = resource_va;
        GUEST(MadeObject, record)->uses = 0;
        GUEST(MadeObject, record)->object = object;
    }
    GUEST(MadeObject, record)->uses++;
    slots->second = resource_va;
    const uint32_t insert[3] = { first_va, second_va, record };
    guest_thiscall(RESOURCE_HASH_INSERT_VA, made_va, 3, insert);
    return object;
}

/* thiscall (resource, found out); ret 8; the result is the object. The first answer is a local
 * under the return address. */
void resources_glue_object_share(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0), found = guest_arg(1);
    g_esp = entry - 16u;
    g_eax = resource_object_share(g_ecx, resource, found, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x000E3540: an object of its own made of a resource, shared with nobody, and loaded. */
static uint32_t resource_object_make(uint32_t maker_va, uint32_t resource_va, uint32_t type_slot_va, uint32_t answer_va)
{
    const uint32_t find[2] = { answer_va, type_slot_va };
    uint32_t object;

    if (!resource_va)
        return 0;
    GUEST_U32(type_slot_va) = GUEST(const MadeFrom, resource_va)->type;
    guest_thiscall(RESOURCE_HASH_FIND_VA, maker_va, 2, find);
    object = guest_thiscall(GUEST(const KeyValuePair, GUEST_U32(answer_va))->value, 0, 0, NULL);
    if (object) {
        GUEST(MadeThing, object)->name = GUEST(const MadeFrom, resource_va)->name;
        guest_thiscall(GUEST(const MadeThingClass, GUEST_U32(object))->load, object, 1, &resource_va);
    }
    return object;
}

/* thiscall (resource); ret 4; the result is the object. It loads itself, whatever that takes:
 * resources_writes_decline. */
void resources_glue_object_make(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = resource_object_make(g_ecx, resource, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E3650: a copy of a shared object that one user may change: its record makes the copy's
 * record, which is remembered under the copy, with one use. That the object is in the table is
 * not tested (kept). */
static uint32_t shared_object_copy(uint32_t maker_va, uint32_t object_va, uint32_t key_slot_va, uint32_t answer_va)
{
    const uint32_t copies_va = maker_va + (uint32_t)offsetof(ObjectMaker, copies);
    const uint32_t inserted_va = answer_va + (uint32_t)sizeof(uint32_t);
    const uint32_t find[2] = { answer_va, key_slot_va };
    uint32_t record, copy;

    if (!object_va)
        return 0;
    guest_thiscall(RESOURCE_HASH_FIND_VA, copies_va, 2, find);
    record = GUEST(const KeyValuePair, GUEST_U32(answer_va))->value;
    copy = guest_thiscall(GUEST(const CopyRecordClass, GUEST_U32(record))->copy, record, 0, NULL);
    GUEST_U32(key_slot_va) = GUEST(const CopyRecord, copy)->object;
    const uint32_t insert[3] = { inserted_va, key_slot_va, copy };
    guest_thiscall(RESOURCE_HASH_INSERT_VA, copies_va, 3, insert);
    GUEST(CopyRecord, copy)->uses++;
    return GUEST(const CopyRecord, copy)->object;
}

/* thiscall (object); ret 4; the result is the copy; two locals under the return address. */
void resources_glue_shared_object_copy(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = entry - 16u;
    g_eax = shared_object_copy(g_ecx, object, entry + 4u, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E3320: a copy of one drawn object's own state: the state makes it. The maker itself is not
 * used. */
static uint32_t object_state_copy(uint32_t state_va)
{
    return guest_thiscall(GUEST(const StateClass, GUEST_U32(state_va))->copy, state_va, 0, NULL);
}

/* thiscall (state); ret 4; the result is the copy. States are of many classes:
 * resources_writes_decline. */
void resources_glue_object_state_copy(void)
{
    g_eax = object_state_copy(guest_arg(0));
    guest_return(4);
}

/* ---- what 0x000E3430 and 0x000E3650 write ---- */

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */
int handles_add_use_ranges(GuestRange *out, int max, int n, int16_t handle);                                     /* handles.c */

/* The makers registered by 0x000E1300 and 0x000E9800 whose objects are one block, set up in place and
 * nothing else. The other two (0x000E01E0, 0x000E0200) also make buffers in the graphics library. */
typedef struct { uint32_t maker, bytes; } MakerSize;
static const MakerSize k_maker_sizes[] = {
    { 0x000E00B0u, 0x5C }, { 0x000E1240u, 0x3C }, { 0x000E0090u, 0x48 }, { 0x000E1290u, 0x30 }, { 0x000E00F0u, 0x8C },
    { 0x000E0C60u, 0x28 }, { 0x000E12D0u, 0x44 }, { 0x000E00D0u, 0x34 }, { 0x000E0220u, 0x9C }, { 0x000E0CF0u, 0x78 },
    { 0x000E9590u, 0xF8 }, { 0x000E95B0u, 0x30 }, { 0x000E9530u, 0xFC }, { 0x000E9550u, 0x150 }, { 0x000E96B0u, 0x30 },
    { 0x000E96F0u, 0x5C }, { 0x000E9570u, 0x64 }, { 0x000E9740u, 0x28 }, { 0x000E95D0u, 0x30 }, { 0x000E97D0u, 0x28 },
};

static uint32_t maker_bytes(uint32_t maker)
{
    for (unsigned i = 0; i < sizeof k_maker_sizes / sizeof k_maker_sizes[0]; i++)
        if (k_maker_sizes[i].maker == maker)
            return k_maker_sizes[i].bytes;
    return 0;
}

/* The value kept under a key, or 0 when it is not there: what 0x0010E290 finds. */
enum { PLACE_TAKEN = 0, PLACE_NEVER_USED = 2 };
typedef struct { uint32_t mask, pairs, is_free, count; } MakerTableParts;     /* is_free: PLACE_... each */
static uint32_t maker_table_value(uint32_t table_va, uint32_t key)
{
    const MakerTableParts *table = GUEST(const MakerTableParts, table_va);
    uint32_t place = key & table->mask;

    for (int32_t i = 0; i <= (int32_t)table->mask; i++, place = (place + 1u) & table->mask) {
        const uint32_t state = GUEST(const uint32_t, table->is_free)[place];
        const KeyValuePair *pair = &GUEST(const KeyValuePair, table->pairs)[place];
        if (state == PLACE_NEVER_USED)
            break;
        if (state == PLACE_TAKEN && pair->key == key)
            return pair->value;
    }
    return 0;
}

/* a pair put into a table: its count, and the first free place from the key's own */
static int maker_insert_ranges(GuestRange *out, int max, int n, uint32_t table_va, uint32_t key)
{
    const MakerTableParts *table = GUEST(const MakerTableParts, table_va);
    uint32_t place = key & table->mask;

    if (n < 0)
        return -1;
    while (!GUEST(const uint32_t, table->is_free)[place])
        place = (place + 1u) & table->mask;
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(MakerTableParts, count), sizeof(uint32_t));
    n = add_write_range(out, max, n, table->is_free + place * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    return add_write_range(out, max, n, table->pairs + place * (uint32_t)sizeof(KeyValuePair), sizeof(KeyValuePair));
}

/* The two arguments and the answer; then a use more of what is there already, or the object, its
 * record and the table. -1 for the two makers left out above. */
int resources_writes_object_share(GuestRange *out, int max)
{
    const uint32_t made_va = g_ecx + (uint32_t)offsetof(ObjectMaker, made), resource = guest_arg(0);
    uint32_t bytes[2] = { 0, sizeof(MadeObject) }, made[2];
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(MakerSlots));

    if (!resource)
        return n;
    n = add_write_range(out, max, n, guest_arg(1), sizeof(uint8_t));
    if (maker_table_value(made_va, resource))
        return add_write_range(out, max, n, maker_table_value(made_va, resource) + (uint32_t)offsetof(MadeObject, uses),
                               sizeof(uint16_t));
    bytes[0] = maker_bytes(maker_table_value(g_ecx, GUEST(const MadeFrom, resource)->type));
    if (!bytes[0])
        return -1;
    n = memory_alloc_run_writes(out, max, n, bytes, 2, made);
    return maker_insert_ranges(out, max, n, made_va, resource);
}

/* The argument, and for a render state's record (the only class of these seen): a new record and
 * state, a use more of each of the state's four handles, and the table, under the new state. */
#define STATE_RECORD_CLASS   0x002347A0u
#define RENDER_STATE_BYTES   0x8Cu
#define RENDER_STATE_HANDLES 4
typedef struct { uint8_t unknown_0x00[0x6C]; int32_t handles[RENDER_STATE_HANDLES]; } HandledState;     /* +0x6C */
_Static_assert(offsetof(HandledState, handles) == 0x6C, "HandledState layout");

int resources_writes_shared_object_copy(GuestRange *out, int max)
{
    const uint32_t copies_va = g_ecx + (uint32_t)offsetof(ObjectMaker, copies), object = guest_arg(0);
    const uint32_t bytes[2] = { sizeof(MadeObject), RENDER_STATE_BYTES };
    uint32_t made[2];
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));

    if (!object)
        return n;
    const uint32_t record = maker_table_value(copies_va, object);
    if (!record || GUEST_U32(record) != STATE_RECORD_CLASS)
        return -1;
    n = memory_alloc_run_writes(out, max, n, bytes, 2, made);
    for (int i = 0; i < RENDER_STATE_HANDLES && n >= 0; i++)
        n = handles_add_use_ranges(out, max, n,
                                   (int16_t)GUEST(const HandledState, GUEST(const CopyRecord, record)->object)->handles[i]);
    return maker_insert_ranges(out, max, n, copies_va, made[1]);
}

/* ---- objects that load themselves from their resource (slot +4 of their classes: (resource)) */

#define SHARED_OBJECT_GET_VA     0x000E3500u /* thiscall (resource): resource_object_share, then loaded if new; not readable yet */
#define OWN_OBJECT_MAKE_VA       0x000E3540u /* thiscall (resource): resource_object_make */
#define RESOURCE_MAKER_GLOBAL_VA 0x00250EF8u /* ObjectMaker * */

/* the global is read again for each: loading one resource may load others */
static uint32_t shared_object_get(uint32_t resource_va)
{
    return guest_thiscall(SHARED_OBJECT_GET_VA, GUEST_U32(RESOURCE_MAKER_GLOBAL_VA), 1, &resource_va);
}

/* 0x000E24F0 (vtable 0x00234308): load a node of the scene: the four objects it uses, shared with whoever else
 * uses them, a state of its own, where it is and its turn. A thing that hangs on it and came without a state
 * makes one. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t parent, unknown_0x0C, unknown_0x10, thing, state;                /* +0x08  resources */
    uint32_t place[3];           /* +0x1C */
    uint32_t turn[4];            /* +0x28 */
    uint32_t unknown_0x38;
    uint32_t flags;              /* +0x3C */
} NodeResource;
_Static_assert(offsetof(NodeResource, state) == 0x18, "NodeResource layout");
_Static_assert(offsetof(NodeResource, flags) == 0x3C, "NodeResource layout");
enum { LOADED_NODE_MOVED = 0x02 };
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t parent;             /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t attached;           /* +0x10  an object that keeps its node at +0x14 */
    uint32_t unknown_0x14;
    uint32_t thing;              /* +0x18 */
    uint32_t state;              /* +0x1C */
    uint32_t place[3];           /* +0x20 */
    uint32_t flags;              /* +0x2C */
    uint32_t unknown_0x30;
    uint8_t  unknown_0x34[0x0C];
    uint32_t turn[4];            /* +0x40 */
} LoadedNode;
_Static_assert(offsetof(LoadedNode, state) == 0x1C, "LoadedNode layout");
_Static_assert(offsetof(LoadedNode, flags) == 0x2C, "LoadedNode layout");
_Static_assert(offsetof(LoadedNode, turn) == 0x40, "LoadedNode layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t node; } AttachedToNode;                         /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t make_state; } NodeThingClass;                   /* +0x20  () */
_Static_assert(offsetof(AttachedToNode, node) == 0x14, "AttachedToNode layout");
_Static_assert(offsetof(NodeThingClass, make_state) == 0x20, "NodeThingClass layout");

static void scene_node_load(uint32_t node_va, uint32_t resource_va)
{
    LoadedNode *node = GUEST(LoadedNode, node_va);
    const NodeResource *resource = GUEST(const NodeResource, resource_va);

    node->parent = shared_object_get(resource->parent);
    node->unknown_0x0C = shared_object_get(resource->unknown_0x0C);
    node->attached = shared_object_get(resource->unknown_0x10);
    node->thing = shared_object_get(resource->thing);
    node->state = guest_thiscall(OWN_OBJECT_MAKE_VA, GUEST_U32(RESOURCE_MAKER_GLOBAL_VA), 1, &resource->state);
    node->flags = resource->flags | LOADED_NODE_MOVED;
    node->unknown_0x30 = resource->unknown_0x38;
    memcpy(node->place, resource->place, sizeof node->place);
    memcpy(node->turn, resource->turn, sizeof node->turn);
    if (node->thing && !node->state)
        node->state = guest_thiscall(GUEST(const NodeThingClass, GUEST_U32(node->thing))->make_state, node->thing, 0, NULL);
    if (node->attached)
        GUEST(AttachedToNode, node->attached)->node = node_va;
}

/* thiscall (resource); ret 4; two saved registers; the one that calls this slot (0x000E3500, 0x000E3540) reads no
 * result. Loading allocates: resources_writes_decline, as for the next two. */
void resources_glue_scene_node_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    scene_node_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E7860: load an object that has a list of other objects, each with a place (three words), and enter what
 * its resource says at +0xA0 under its name in the map at *0x00278A50. */
#define NAMED_WORDS_MAP_VA 0x00278A50u
#define MAP_ENTER_VA       0x000D3910u       /* thiscall (key, value): map_insert_nonzero */
typedef struct {
    uint8_t  unknown_0x00[0x9C];
    uint16_t word_0x9C;
    uint16_t unknown_0x9E;
    uint32_t named_word;         /* +0xA0 */
    uint32_t objects;            /* +0xA4  resources, `count` of them */
    int32_t  count;              /* +0xA8 */
    uint32_t places;             /* +0xAC  PlacedWords * */
} PlacedListResource;
_Static_assert(offsetof(PlacedListResource, word_0x9C) == 0x9C, "PlacedListResource layout");
_Static_assert(offsetof(PlacedListResource, places) == 0xAC, "PlacedListResource layout");
typedef struct { uint32_t word[3]; } PlacedWords;
typedef struct { uint32_t object; PlacedWords place; } PlacedListEntry;
_Static_assert(sizeof(PlacedListEntry) == 0x10, "PlacedListEntry size");
typedef struct {
    uint32_t vtable, name;
    uint32_t entries;            /* +0x08  PlacedListEntry * */
    int32_t  count;              /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t resource;           /* +0x14 */
    uint16_t word_0x18;
} PlacedList;
_Static_assert(offsetof(PlacedList, word_0x18) == 0x18, "PlacedList layout");

/* The argument's slot ends as the offset of the next place, when there was one (kept). */
static void placed_list_load(uint32_t self, uint32_t *resource_slot)
{
    PlacedList *list = GUEST(PlacedList, self);
    const PlacedListResource *resource = GUEST(const PlacedListResource, *resource_slot);
    const uint32_t bytes = (uint32_t)resource->count * (uint32_t)sizeof(PlacedListEntry);

    list->resource = *resource_slot;
    list->word_0x18 = resource->word_0x9C;
    const int32_t count = resource->count;
    list->entries = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    list->count = count;
    if (resource->count > 0)
        *resource_slot = 0;
    for (int32_t i = 0; i < resource->count; i++) {
        PlacedListEntry *entry = &GUEST(PlacedListEntry, list->entries)[i];
        entry->object = shared_object_get(GUEST(const uint32_t, resource->objects)[i]);
        GUEST(PlacedListEntry, list->entries)[i].place = GUEST(const PlacedWords, resource->places)[i];
        *resource_slot = (uint32_t)(i + 1) * (uint32_t)sizeof(PlacedWords);
    }
    const uint32_t named[2] = { list->name, resource->named_word };
    guest_thiscall(MAP_ENTER_VA, GUEST_U32(NAMED_WORDS_MAP_VA), 2, named);
}

/* thiscall (resource); ret 4; four saved registers; no result is read, as above. The allocation gets the
 * resource's 16 bits in its low half of ecx and does not look. */
void resources_glue_placed_list_load(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    placed_list_load(g_ecx, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000F38C0 (vtable 0x00234890): load an object that uses two others and has three words of its own. */
typedef struct { uint8_t unknown_0x00[0xB4]; uint32_t first, second, word[3]; } PairUserResource;     /* +0xB4 */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t first;              /* +0x1C */
    uint32_t word[3];            /* +0x20 */
    uint32_t second;             /* +0x2C */
} PairUser;
_Static_assert(offsetof(PairUserResource, first) == 0xB4, "PairUserResource layout");
_Static_assert(offsetof(PairUser, second) == 0x2C, "PairUser layout");

static void pair_user_load(PairUser *user, const PairUserResource *resource)
{
    user->first = shared_object_get(resource->first);
    user->second = shared_object_get(resource->second);
    memcpy(user->word, resource->word, sizeof user->word);
}

/* thiscall (resource); ret 4; two saved registers; no result is read, as above */
void resources_glue_pair_user_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    pair_user_load(GUEST(PairUser, g_ecx), GUEST(const PairUserResource, resource));
    g_esp = entry;
    guest_return(4);
}

/* 0x000E3390: forget every object made of a resource (0x000E3330 destroys them), then go through the copies: each
 * one's count of uses is read and written back as it was (kept; the check it was for is not in this build). */
#define MADE_OBJECTS_DESTROY_VA  0x000E3330u /* thiscall on the table (); not readable yet */

static void object_maker_empty(uint32_t maker_va)
{
    const MakerTableParts *copies = GUEST(const MakerTableParts, maker_va + (uint32_t)offsetof(ObjectMaker, copies));

    guest_thiscall(MADE_OBJECTS_DESTROY_VA, maker_va + (uint32_t)offsetof(ObjectMaker, made), 0, NULL);
    for (int32_t i = 0; i < (int32_t)(copies->mask + 1u); i++) {
        if (GUEST(const uint32_t, copies->is_free)[i] != PLACE_TAKEN)
            continue;
        CopyRecord *record = GUEST(CopyRecord, GUEST(const KeyValuePair, copies->pairs)[i].value);
        const uint16_t uses = record->uses;
        record->uses = uses;
    }
}

/* thiscall, no arguments; plain ret; one saved register; the one caller reads no result. The objects are of
 * many classes: resources_writes_decline. */
void resources_glue_object_maker_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    object_maker_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000DB1A0 (slot +0x14 of the vtables 0x0022B510 and 0x00233B18): the data of the resource with this type
 * and name for a waiter: its address, or 0 when there is none or it has to be read first (resource_touch). */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t find_handle; } HandleFinderVtable;      /* +0x18  (type, name) */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x4A24]; uint32_t level; } TouchManager;      /* +0x4A28 */
typedef struct { uint8_t unknown_0x00[0x4B4]; uint32_t cache; } TouchLevel;                   /* +0x4B4 */
_Static_assert(offsetof(HandleFinderVtable, find_handle) == 0x18, "HandleFinderVtable layout");
_Static_assert(offsetof(TouchManager, level) == 0x4A28, "TouchManager layout");
_Static_assert(offsetof(TouchLevel, cache) == 0x4B4, "TouchLevel layout");

static uint32_t resource_data_for(uint32_t manager_va, uint32_t type, uint32_t name, uint32_t waiter)
{
    const TouchManager *manager = GUEST(const TouchManager, manager_va);
    const uint32_t wanted[2] = { type, name };
    const uint32_t handle = guest_thiscall(GUEST(const HandleFinderVtable, manager->vtable)->find_handle, manager_va, 2, wanted);
    if (!handle)
        return 0;
    const uint32_t args[2] = { handle, waiter };
    return guest_thiscall(RESOURCE_TOUCH_VA, GUEST(const TouchLevel, manager->level)->cache, 2, args);
}

/* thiscall (type, name, waiter or 0); ret 0xC; one saved register */
void resources_glue_data_for(void)
{
    const uint32_t entry = g_esp, type = guest_arg(0), name = guest_arg(1), waiter = guest_arg(2);
    g_esp = entry - 4u;
    g_eax = resource_data_for(g_ecx, type, name, waiter);
    g_esp = entry;
    guest_return(12);
}

/* 0x000DCDE0 (the only slot of the vtable 0x00233BBC, an interface at +0x08 of a resource file): a read has
 * ended. A block's read goes to the cache's own routine; one of the file's header parts, marked by a bit of
 * the last argument, to the routine for the state the file is in, or straight to the state after it. */
#define FILE_READ_OF_HEADER   0x08000000u
#define FILE_FROM_READER      8u                 /* the interface's place in the file */
#define FILE_READ_BLOCK_VA    0x000DE690u        /* all five: thiscall (the four arguments) */
#define FILE_READ_STATE_3_VA  0x000DC050u
#define FILE_READ_STATE_7_VA  0x000DC970u
#define FILE_READ_STATE_8_VA  0x000DC090u
#define FILE_READ_STATE_12_VA 0x000DC0C0u
enum { FILE_STATE_10 = 0x0A, FILE_STATE_17 = 0x11, FILE_STATE_FAILED = 0x15 };
typedef struct {
    uint32_t vtable;
    uint32_t unknown_0x04;
    uint32_t state;              /* +0x08 */
    uint8_t  unknown_0x0C[0x4A0];
    uint32_t cache;              /* +0x4AC */
} FileReader;
typedef struct { uint32_t unknown_0x00[2]; int32_t result; uint32_t what; } FileReadEnd;      /* what the reader is told */
_Static_assert(offsetof(FileReader, state) == 0x08, "FileReader layout");
_Static_assert(offsetof(FileReader, cache) == 0x4AC, "FileReader layout");

static uint32_t file_header_read_routine(uint32_t state)
{
    switch (state) {
    case 3:  return FILE_READ_STATE_3_VA;
    case 7:  return FILE_READ_STATE_7_VA;
    case 8:  return FILE_READ_STATE_8_VA;
    case 12: return FILE_READ_STATE_12_VA;
    default: return 0;
    }
}

static void file_read_ended(uint32_t reader_va, const FileReadEnd *end)
{
    FileReader *reader = GUEST(FileReader, reader_va);
    const uint32_t args[4] = { end->unknown_0x00[0], end->unknown_0x00[1], (uint32_t)end->result, end->what };
    if (!(end->what & FILE_READ_OF_HEADER)) {
        guest_thiscall(FILE_READ_BLOCK_VA, reader->cache, 4, args);
        return;
    }
    const uint32_t routine = file_header_read_routine(reader->state);
    if (routine)
        guest_thiscall(routine, reader_va - FILE_FROM_READER, 4, args);
    else if (reader->state == FILE_STATE_17)
        reader->state = end->result >= 0 ? FILE_STATE_10 : FILE_STATE_FAILED;
}

/* thiscall, four arguments; tail jumps whose targets pop them: ret 0x10; no result: eax is left from the
 * test or by the routine called. The last argument's slot is written back as it was. */
void resources_glue_file_read_ended(void)
{
    file_read_ended(g_ecx, GUEST(const FileReadEnd, g_esp + 4u));
    guest_return((uint32_t)sizeof(FileReadEnd));
}

/* 0x000679C0: does any character type of one of a spawner's two lists have something in the list at its
 * +0x1F4 (the first word there, a count by its place, is not 0)? What the two lists tell apart, and what
 * is counted, is not known. */
#define CHARACTER_TYPE 0x1D9D48ECu                     /* resource type CRC */
typedef struct { uint32_t count, names[]; } NameList;
typedef struct {
    uint8_t  unknown_0x000[0x4E0];
    uint32_t types[2];           /* +0x4E0  NameList * */
} SpawnerTypes;
_Static_assert(offsetof(SpawnerTypes, types) == 0x4E0, "SpawnerTypes layout");
typedef struct { uint8_t unknown_0x000[0x1F4]; uint32_t counted; } CountedCharacterType;      /* +0x1F4  -> count */
_Static_assert(offsetof(CountedCharacterType, counted) == 0x1F4, "CountedCharacterType layout");

/* the list's count is read again at each step, and a type that is not loaded is not expected (kept) */
static uint32_t spawner_types_any_counted(const SpawnerTypes *spawner, bool second)
{
    const NameList *list = GUEST(const NameList, spawner->types[second ? 1 : 0]);
    uint32_t found = 0;
    for (uint32_t i = 0; i != list->count; i++) {
        const uint32_t type = find_by_type(CHARACTER_TYPE, list->names[i]);
        if (GUEST_U32(GUEST(const CountedCharacterType, type)->counted) != 0)
            found++;
    }
    return found != 0;
}

/* thiscall, one argument of which the low byte is tested, ret 4, three saved registers; 0 or 1. Finding a
 * type writes nothing: resources_writes_none. */
void resources_glue_spawner_types_any_counted(void)
{
    const uint32_t entry = g_esp;
    const bool second = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 12u;
    g_eax = spawner_types_any_counted(GUEST(const SpawnerTypes, g_ecx), second);
    g_esp = entry;
    guest_return(4);
}


/* 0x000970C0: point the object at 0x00265CB0 at the resource a level names, and empty its two lists. */
#define NAMED_LISTS_GLOBAL_VA  0x00265CB0u
#define NAMED_LISTS_TYPE       0xED5F16B8u
#define NAMED_LIST_ERASE_VA    0x000950C0u   /* thiscall (first, last): elements of 12 bytes */
enum { NAMED_LIST_ELEMENT = 12 };
typedef struct { uint32_t count, capacity, data; } NamedList;
typedef struct { uint32_t resource; NamedList lists[2]; } NamedLists;                /* +0x04, +0x10 */
_Static_assert(sizeof(NamedLists) == 0x1C && offsetof(NamedLists, lists) == 4, "NamedLists layout");

static void named_lists_reset(uint32_t name)
{
    const uint32_t resource = find_by_type(NAMED_LISTS_TYPE, name);
    GUEST(NamedLists, GUEST_U32(NAMED_LISTS_GLOBAL_VA))->resource = resource;
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t owner = GUEST_U32(NAMED_LISTS_GLOBAL_VA);     /* read anew for each */
        const uint32_t list_va = owner + (uint32_t)(offsetof(NamedLists, lists) + i * sizeof(NamedList));
        const NamedList *list = GUEST(const NamedList, list_va);
        const uint32_t all[2] = { list->data, list->data + list->count * NAMED_LIST_ELEMENT };
        guest_thiscall(NAMED_LIST_ERASE_VA, list_va, 2, all);
    }
}

/* the name in ecx; one saved register; eax says whether the resource is there, which the caller does not read */
void resources_glue_named_lists_reset(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    named_lists_reset(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* erasing up to the end moves no element: the counts, declared with the rest of the object */
int resources_writes_named_lists_reset(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(NAMED_LISTS_GLOBAL_VA), sizeof(NamedLists));
}

/* 0x000975A0: construct a holder of one resource: it finds it at once (0 when it is not loaded). */
#define HELD_RESOURCE_TYPE 0x550ED3F5u
#define HELD_RESOURCE_NAME 0x59CE7BCBu
typedef struct { uint32_t resource; } ResourceHolder;

static void resource_holder_construct(ResourceHolder *holder)
{
    holder->resource = 0;
    holder->resource = find_by_type(HELD_RESOURCE_TYPE, HELD_RESOURCE_NAME);
}

/* thiscall, no arguments; one saved register; eax = this */
void resources_glue_resource_holder_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    resource_holder_construct(GUEST(ResourceHolder, self));
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}
int resources_writes_resource_holder_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ResourceHolder));
}

/* 0x00097B00: find the tuning resource. Before that the original fills a block of defaults of the same kind on its
 * own stack, and drops it. */
#define TUNING_CONSTRUCT_VA  0x00097950u     /* thiscall on the block */
#define TUNING_RESOURCE_TYPE 0x572EB5B2u
#define TUNING_RESOURCE_NAME 0x1ACCF75Fu
enum { TUNING_BLOCK_BYTES = 0x104 };

static uint32_t tuning_resource_find(uint32_t defaults_va)
{
    guest_thiscall(TUNING_CONSTRUCT_VA, defaults_va, 0, NULL);
    return find_by_type(TUNING_RESOURCE_TYPE, TUNING_RESOURCE_NAME);
}

/* no arguments; the block is all of the frame */
void resources_glue_tuning_resource_find(void)
{
    const uint32_t entry = g_esp, defaults = entry - TUNING_BLOCK_BYTES;
    g_esp = defaults;
    g_eax = tuning_resource_find(defaults);
    g_esp = entry;
    guest_return(0);
}


/* 0x000E3500: the object made of a resource, shared (0x000E3430); one made just now is told to load the
 * resource. This is how everything drawn gets its models, materials and textures. */
#define OBJECT_SHARE_VA 0x000E3430u          /* thiscall (resource, found out: a byte) */

static uint32_t resource_object_get(uint32_t maker_va, uint32_t resource_va, uint32_t found_va)
{
    const uint32_t share[2] = { resource_va, found_va };
    *GUEST(uint8_t, found_va) = 0;
    const uint32_t object = guest_thiscall(OBJECT_SHARE_VA, maker_va, 2, share);
    if (!*GUEST(const uint8_t, found_va) && object)
        guest_thiscall(GUEST(const MadeThingClass, GUEST_U32(object))->load, object, 1, &resource_va);
    return object;
}

/* thiscall (resource); ret 4; the result is the object, or 0. `found` is the top byte of the word under
 * the return address, two saved registers below it. Loading has no bound: resources_writes_decline. */
void resources_glue_object_get(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = resource_object_get(g_ecx, resource, entry - 1u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E3330: destroy everything in the maker's table of what has been made: each object, after its
 * method +0x08, then its record; the place in the table is given back. */
#define MAKER_PLACE_RELEASE_VA 0x000909C0u   /* thiscall (place) */
#define MAKER_FREE_VA          0x0006B710u   /* (block) */
typedef struct { uint32_t destroy, unknown_0x04, unload; } MadeThingEnd;                  /* (flags), +0x08 () */
_Static_assert(offsetof(MadeThingEnd, unload) == 8, "MadeThingEnd layout");

static void made_object_destroy(uint32_t record_va)
{
    const MadeObject *made = GUEST(const MadeObject, record_va);
    const uint32_t destroy_and_free = 1;
    guest_thiscall(GUEST(const MadeThingEnd, GUEST_U32(made->object))->unload, made->object, 0, NULL);
    const uint32_t object = made->object;
    if (object)
        guest_thiscall(GUEST(const MadeThingEnd, GUEST_U32(object))->destroy, object, 1, &destroy_and_free);
    guest_thiscall(MAKER_FREE_VA, 0, 1, &record_va);
}

static void made_table_clear(uint32_t table_va)
{
    const MakerTableParts *table = GUEST(const MakerTableParts, table_va);
    for (int32_t i = 0; i <= (int32_t)table->mask; i++) {
        if (GUEST(const uint32_t, table->is_free)[i] != PLACE_TAKEN)
            continue;
        const uint32_t record = GUEST(const KeyValuePair, table->pairs)[i].value, place = (uint32_t)i;
        if (record)
            made_object_destroy(record);
        guest_thiscall(MAKER_PLACE_RELEASE_VA, table_va, 1, &place);
    }
}

/* thiscall on the table; plain ret; three saved registers; its callers (0x000E3390, 0x000E3870) use no
 * result. resources_writes_decline. */
void resources_glue_made_table_clear(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    made_table_clear(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* ---- models and their drawn objects' states ---- */

#define ANIMATION_TABLES_PTR_VA 0x002745B4u  /* -> ModelStateTable */
#define OBJECT_MAKER_PTR_VA     0x00250EF8u  /* -> ObjectMaker */
#define MODEL_NUMBER_VA         0x000CE640u  /* thiscall (key): its place, or -1 */
#define OBJECT_STATE_COPY_VA    0x000E3320u  /* thiscall (state): a copy of it */
#define OBJECT_ADD_USE_VA       0x000E37E0u  /* thiscall (object): the object, with one use more */
#define NO_MODEL_NUMBER         0xFFFFFFFFu

typedef struct { uint32_t unknown_0x00, key; } KeyedModel;                                /* +0x04 */
typedef struct { uint8_t unknown_0x0000[0x3004]; uint32_t states[0x100]; } ModelStateTable;   /* +0x3004 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t state; } ModelWithState;            /* +0x44 */
_Static_assert(offsetof(ModelStateTable, states) == 0x3004, "ModelStateTable layout");
_Static_assert(offsetof(ModelWithState, state) == 0x44, "ModelWithState layout");

static uint32_t model_state_copy(uint32_t state)
{
    return state ? guest_thiscall(OBJECT_STATE_COPY_VA, GUEST_U32(OBJECT_MAKER_PTR_VA), 1, &state) : 0;
}

/* 0x000F0900 (slot +0x20 of the model vtables 0x00234220 and 0x00234CBC): a new state for one drawn
 * object of this model: a copy of the one the table keeps under the model's key, or 0. */
static uint32_t boned_model_make_state(const KeyedModel *model)
{
    const uint32_t key = model->key;
    const uint32_t number = guest_thiscall(MODEL_NUMBER_VA, GUEST_U32(ANIMATION_TABLES_PTR_VA), 1, &key);
    if (number == NO_MODEL_NUMBER)
        return 0;
    return model_state_copy(GUEST(const ModelStateTable, GUEST_U32(ANIMATION_TABLES_PTR_VA))->states[number]);
}

/* 0x000F3990 (the same slot of the models at 0x0023481C and 0x00234854): a copy of the state the model
 * holds itself, or 0. */
static uint32_t simple_model_make_state(const ModelWithState *model)
{
    return model_state_copy(model->state);
}

/* both: thiscall, no arguments; plain ret; the result is the state. States are of many classes:
 * resources_writes_decline. */
void resources_glue_boned_model_make_state(void)
{
    g_eax = boned_model_make_state(GUEST(const KeyedModel, g_ecx));
    guest_return(0);
}

void resources_glue_simple_model_make_state(void)
{
    g_eax = simple_model_make_state(GUEST(const ModelWithState, g_ecx));
    guest_return(0);
}

/* 0x000F81E0: look for the resource whose name is at 0x00285D18 in the manager's first database and then
 * in the level's, and keep where it is. Not found, the place kept is left as it was. */
#define KEPT_RESOURCE_TYPE     0xD2BB2C13u   /* type CRC; the word is not known */
#define KEPT_RESOURCE_NAME_VA  0x00285D18u
#define KEPT_RESOURCE_VA       0x00285D1Cu
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t find_first; } FirstFinderVtable;    /* +0x1C  (type, name) */
_Static_assert(offsetof(FirstFinderVtable, find_first) == 0x1C, "FirstFinderVtable layout");

static bool kept_resource_find(void)
{
    const uint32_t manager = resource_manager_va(), vtable = GUEST(const ResourceManager, manager)->vtable;
    const uint32_t wanted[2] = { KEPT_RESOURCE_TYPE, GUEST_U32(KEPT_RESOURCE_NAME_VA) };
    uint32_t found = guest_call(GUEST(const FirstFinderVtable, vtable)->find_first, manager, vtable, 2, wanted);
    if (!found)
        found = find_by_type(KEPT_RESOURCE_TYPE, GUEST_U32(KEPT_RESOURCE_NAME_VA));
    if (!found)
        return false;
    GUEST_U32(KEPT_RESOURCE_VA) = found;
    return true;
}

/* no arguments; plain ret; al */
void resources_glue_kept_resource_find(void)
{
    const bool found = kept_resource_find();
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(0);
}

/* both lookups write only their own arguments' slots, below this routine's stack */
int resources_writes_kept_resource_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, KEPT_RESOURCE_VA, sizeof(uint32_t));
}

/* 0x001000C0: give a thing its material by name, the first time one is found, with a use more of
 * it. One it has already is kept, though the name is still looked up. */
#define MATERIAL_RESOURCE_TYPE 0x9709513Eu   /* type CRC; the word is not known */
typedef struct { uint8_t unknown_0x000[0x128]; uint32_t material; } NamedMaterialUser;    /* +0x128 */
_Static_assert(offsetof(NamedMaterialUser, material) == 0x128, "NamedMaterialUser layout");

static void material_set_by_name(uint32_t user_va, uint32_t name_va, uint32_t *argument_slot)
{
    NamedMaterialUser *user = GUEST(NamedMaterialUser, user_va);
    const uint32_t manager = guest_thiscall(RESOURCE_OWNER_VA, user_va, 0, NULL);
    const uint32_t vtable = GUEST(const ResourceManager, manager)->vtable;
    const uint32_t wanted[2] = { MATERIAL_RESOURCE_TYPE, guest_call(STRING_CRC_VA, name_va, 0, 0, NULL) };
    const uint32_t material = guest_thiscall(GUEST(const ResourceManagerVtable, vtable)->find, manager, 2, wanted);
    if (!material || user->material)
        return;
    user->material = material;
    *argument_slot = material;       /* the last call is a jump: this is its argument */
    guest_thiscall(OBJECT_ADD_USE_VA, GUEST_U32(OBJECT_MAKER_PTR_VA), 1, argument_slot);
}

/* thiscall (name); ret 4; its caller reads no result. The first use of a material makes a record
 * of its class: resources_writes_decline. */
void resources_glue_material_set_by_name(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 12u;
    material_set_by_name(g_ecx, name, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0010F040: name the three curves a track plays (0x0010F680 sets its position) and say whether it is
 * driven by hand. A curve not asked for (0) keeps what was there; one asked for and not found is 0.
 * With at least one, the track's bit 0 is cleared. The second and third share a flag (kept). */
#define TRACK_CURVE_TYPE 0xA59BEED0u         /* type CRC; the word is not known */
enum { CURVE_TRACK_BIT_0 = 0x01, CURVE_TRACK_BY_HAND = 0x08, CURVE_TRACK_HAS_FIRST = 0x10, CURVE_TRACK_HAS_OTHERS = 0x20 };
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t second;             /* +0x1C */
    uint32_t first;              /* +0x20 */
    uint32_t third;              /* +0x24 */
    uint32_t flags;              /* +0x28 */
} NamedCurveTrack;
_Static_assert(offsetof(NamedCurveTrack, flags) == 0x28, "NamedCurveTrack layout");

static void track_curve_find(NamedCurveTrack *track, uint32_t *curve, uint32_t name, uint32_t flag)
{
    if (!name)
        return;
    *curve = find_by_type(TRACK_CURVE_TYPE, name);
    if (*curve)
        track->flags |= flag;
}

static bool track_set_curves(NamedCurveTrack *track, uint32_t first, uint32_t second, uint32_t third, bool by_hand)
{
    track_curve_find(track, &track->first, first, CURVE_TRACK_HAS_FIRST);
    track_curve_find(track, &track->second, second, CURVE_TRACK_HAS_OTHERS);
    track_curve_find(track, &track->third, third, CURVE_TRACK_HAS_OTHERS);
    if (by_hand)
        track->flags |= CURVE_TRACK_BY_HAND;
    else
        track->flags &= ~(uint32_t)CURVE_TRACK_BY_HAND;
    if (!track->first && !track->second && !track->third)
        return false;
    track->flags &= ~(uint32_t)CURVE_TRACK_BIT_0;
    return true;
}

/* thiscall (first, second, third, by hand: a byte); ret 0x10; al */
void resources_glue_track_set_curves(void)
{
    const bool any = track_set_curves(GUEST(NamedCurveTrack, g_ecx), guest_arg(0), guest_arg(1), guest_arg(2),
                                      (guest_arg(3) & 0xFFu) != 0);
    g_eax = (g_eax & ~0xFFu) | (any ? 1u : 0u);
    guest_return(0x10);
}

int resources_writes_track_set_curves(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(NamedCurveTrack, second),
                           (uint32_t)(sizeof(NamedCurveTrack) - offsetof(NamedCurveTrack, second)));
}


/* 0x00069590: how much a spawner is due: the sum of a number kept in each active entry of its table that has
 * a type with something counted, or 1 when that sum is 0. An entry that is the one of its list the mode picks
 * counts 1. For any other the ratio has to be 1 (to a millionth) and two numbers equal, else the answer
 * is 0. What the entries are is not known. */
#define SPAWN_MODE_PLACE_VA    0x0025AB64u   /* -> -> the mode */
#define TYPES_ANY_COUNTED_VA   0x000679C0u   /* thiscall on the spawner: (which list) -> bool */
#define SCALAR_MAGNITUDE_VA    0x000D41A0u   /* (x) -> float */
#define RATIO_SLACK_VA         0x0022AFCCu   /* 1e-6f */
enum { SPAWN_MODE_1 = 1 };
typedef struct {
    uint32_t id;
    uint8_t  unknown_0x04[0x0C];
    float    ratio;              /* +0x10 */
    uint32_t number, wanted;     /* +0x14, +0x18 */
    uint8_t  unknown_0x1C[0x1C];
    uint8_t  active;             /* +0x38 */
    uint8_t  unknown_0x39[0x1B];
} SpawnEntry;
_Static_assert(offsetof(SpawnEntry, ratio) == 0x10, "SpawnEntry layout");
_Static_assert(offsetof(SpawnEntry, active) == 0x38, "SpawnEntry layout");
_Static_assert(sizeof(SpawnEntry) == 0x54, "SpawnEntry size");
typedef struct { uint32_t count; SpawnEntry entry[]; } SpawnTable;
typedef struct {
    uint8_t  unknown_0x000[0x4DC];
    uint32_t table;              /* +0x4DC  SpawnTable * */
    uint8_t  unknown_0x4E0[8];
    uint32_t picked[2];          /* +0x4E8  an entry's id: in mode 1, and in the others */
} SpawnerWithTable;
_Static_assert(offsetof(SpawnerWithTable, table) == 0x4DC, "SpawnerWithTable layout");
_Static_assert(offsetof(SpawnerWithTable, picked) == 0x4E8, "SpawnerWithTable layout");

static bool spawn_entry_settled(const SpawnEntry *entry)
{
    const float off = (float)x87_sub(entry->ratio, *GUEST(const float, GAME_FLOAT_1_VA));
    uint32_t bits;
    memcpy(&bits, &off, sizeof bits);
    guest_thiscall(SCALAR_MAGNITUDE_VA, 0, 1, &bits);
    return guest_pop_st0() <= *GUEST(const float, RATIO_SLACK_VA) && entry->number == entry->wanted;
}

/* `flag`: the original's own argument (the spawner), whose low byte it reuses to say whether an entry is
 * the picked one, and hands on whole. The table and its count are read again after each entry. */
static uint32_t spawner_due(uint32_t spawner_va, uint32_t *flag)
{
    const SpawnerWithTable *spawner = GUEST(const SpawnerWithTable, spawner_va);
    const uint32_t mode = GUEST_U32(GUEST_U32(GUEST_U32(SPAWN_MODE_PLACE_VA)));
    const uint32_t picked = spawner->picked[mode == SPAWN_MODE_1 ? 0 : 1];
    uint32_t at = spawner->table + (uint32_t)offsetof(SpawnTable, entry), due = 0;
    while (at != spawner->table + (uint32_t)offsetof(SpawnTable, entry)
                 + GUEST(const SpawnTable, spawner->table)->count * (uint32_t)sizeof(SpawnEntry)) {
        const SpawnEntry *entry = GUEST(const SpawnEntry, at);
        at += (uint32_t)sizeof(SpawnEntry);
        if (!entry->active)
            continue;
        const bool is_picked = entry->id == picked;
        *flag = (*flag & ~0xFFu) | (is_picked ? 1u : 0u);
        if (!(guest_thiscall(TYPES_ANY_COUNTED_VA, spawner_va, 1, flag) & 0xFFu))
            continue;
        if (!is_picked && !spawn_entry_settled(entry))
            return 0;
        due += is_picked ? 1u : entry->wanted;
    }
    return due ? due : 1u;
}

/* one stack argument, ret 4; one local and four saved registers; eax. The argument's slot is scratch. */
void resources_glue_spawner_due(void)
{
    const uint32_t entry = g_esp, spawner = guest_arg(0);
    g_esp = entry - 20u;
    g_eax = spawner_due(spawner, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

int resources_writes_spawner_due(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, (uint32_t)sizeof(uint32_t));
}


/* ---- the materials of the ambient effects ----
 * Butterflies, dust, flowers, leaves and paper: each keeps the one material it draws with in a word of its own.
 * 0x000B0FC0 finds a material by its file name and counts one more use of it; 0x000B1000 gives a use back. */
#define EFFECT_MATERIAL_GET_VA  0x000B0FC0u  /* the file name in a register -> the material, or 0 */
#define EFFECT_MATERIAL_DROP_VA 0x000B1000u  /* the material in a register; 0: nothing */
#define BUTTERFLY_FILE_NAME_VA  0x002303A8u  /* "we_effects//we_butterfly.BMATERIAL" */
#define DUST_FILE_NAME_VA       0x00230414u  /* "we_effects//we_dust.BMATERIAL" */
#define FLOWER_FILE_NAME_VA     0x00230470u  /* "we_effects//we_flower.BMATERIAL" */
#define LEAF_FILE_NAME_VA       0x002304C4u  /* "we_effects//we_leaf.BMATERIAL" */
#define PAPER_FILE_NAME_VA      0x00230528u  /* "we_effects//we_paper.BMATERIAL" */
#define BUTTERFLY_MATERIAL_VA   0x00265CC8u
#define DUST_MATERIAL_VA        0x00266278u
#define FLOWER_MATERIAL_VA      0x00267EA8u
#define LEAF_MATERIAL_VA        0x0026A4C0u
#define PAPER_MATERIAL_VA       0x0026C280u

static void effect_material_get(uint32_t kept_va, uint32_t file_name)
{
    *GUEST(uint32_t, kept_va) = guest_thiscall(EFFECT_MATERIAL_GET_VA, file_name, 0, NULL);
}

static void effect_material_drop(uint32_t kept_va)
{
    guest_thiscall(EFFECT_MATERIAL_DROP_VA, *GUEST(const uint32_t, kept_va), 0, NULL);
    *GUEST(uint32_t, kept_va) = 0;
}

/* 0x000AB5E0, 0x000ABE70, 0x000AD3C0, 0x000ADF50, 0x000AE980: find the material */
static void butterfly_material_get(void) { effect_material_get(BUTTERFLY_MATERIAL_VA, BUTTERFLY_FILE_NAME_VA); }
static void dust_material_get(void)      { effect_material_get(DUST_MATERIAL_VA, DUST_FILE_NAME_VA); }
static void flower_material_get(void)    { effect_material_get(FLOWER_MATERIAL_VA, FLOWER_FILE_NAME_VA); }
static void leaf_material_get(void)      { effect_material_get(LEAF_MATERIAL_VA, LEAF_FILE_NAME_VA); }
static void paper_material_get(void)     { effect_material_get(PAPER_MATERIAL_VA, PAPER_FILE_NAME_VA); }

/* 0x000AB5F0, 0x000ABE80, 0x000AD3D0, 0x000ADF60, 0x000AE990: and give it back */
static void butterfly_material_drop(void) { effect_material_drop(BUTTERFLY_MATERIAL_VA); }
static void dust_material_drop(void)      { effect_material_drop(DUST_MATERIAL_VA); }
static void flower_material_drop(void)    { effect_material_drop(FLOWER_MATERIAL_VA); }
static void leaf_material_drop(void)      { effect_material_drop(LEAF_MATERIAL_VA); }
static void paper_material_drop(void)     { effect_material_drop(PAPER_MATERIAL_VA); }

/* All ten: no arguments, not even in registers; plain ret; their callers (0x000AFA60, 0x000AF7B0) read no
 * result. A first use may make a record, the last one deletes the material: resources_writes_decline. */
void resources_glue_butterfly_material_get(void)  { butterfly_material_get();  guest_return(0); }
void resources_glue_dust_material_get(void)       { dust_material_get();       guest_return(0); }
void resources_glue_flower_material_get(void)     { flower_material_get();     guest_return(0); }
void resources_glue_leaf_material_get(void)       { leaf_material_get();       guest_return(0); }
void resources_glue_paper_material_get(void)      { paper_material_get();      guest_return(0); }
void resources_glue_butterfly_material_drop(void) { butterfly_material_drop(); guest_return(0); }
void resources_glue_dust_material_drop(void)      { dust_material_drop();      guest_return(0); }
void resources_glue_flower_material_drop(void)    { flower_material_drop();    guest_return(0); }
void resources_glue_leaf_material_drop(void)      { leaf_material_drop();      guest_return(0); }
void resources_glue_paper_material_drop(void)     { paper_material_drop();     guest_return(0); }


/* ---- a resource file: the pieces it has read, and the blocks it keeps in memory ----
 *
 * The same object as ResourceDatabase (its methods: the vtable 0x00233BC4), as the reading of it goes. */
#define FILE_PIECE_GIVE_BACK_VA 0x0019EB40u  /* thiscall on a set's body: (block number, whose slot +0x04 takes the pages) */
#define FILE_SET_END_VA         0x0019E770u  /* thiscall on the set; does nothing in the end */
#define FILE_SET_OPEN_VA        0x0019E780u  /* thiscall on the set: (name) */
#define FILE_NO_BLOCK           0xFFFFFFFFu
#define FILE_SET_BODY           0x104u       /* the set's body, after the name it was opened by */
enum { FILE_PIECES = 4, FILE_STATE_OPENED = 1, FILE_STATE_CLOSED = 0x17 };
typedef struct { uint32_t unknown_0x00, give_back; } PageOwnerVtable;                      /* +0x04  (record), 0x000DBAF0 */
typedef struct { uint32_t pages, unknown_0x04[3]; } FilePiece;                             /* pages: 0 when there are none */
typedef struct {
    uint32_t  vtable;
    uint8_t   unknown_0x04[0x0C];
    uint32_t  state;             /* +0x10 */
    uint8_t   unknown_0x14[0x0C];
    FilePiece pieces[FILE_PIECES];   /* +0x20 */
    uint8_t   unknown_0x60[0x4AC];
    uint8_t   first_set[0x690];  /* +0x50C  the ResourceSet inside the file itself */
    uint32_t  sets[2];           /* +0xB9C  as ResourceDatabase.sets_va */
} ResourceFile;
_Static_assert(offsetof(ResourceFile, state) == 0x10, "ResourceFile layout");
_Static_assert(offsetof(ResourceFile, pieces) == 0x20, "ResourceFile layout");
_Static_assert(offsetof(ResourceFile, first_set) == 0x50C, "ResourceFile layout");
_Static_assert(offsetof(ResourceFile, sets) == offsetof(ResourceDatabase, sets_va), "ResourceFile layout");

static uint32_t file_piece_va(uint32_t file_va, int32_t i)
{
    return file_va + (uint32_t)offsetof(ResourceFile, pieces) + (uint32_t)i * (uint32_t)sizeof(FilePiece);
}

static void file_piece_give_back(uint32_t file_va, uint32_t piece_va)
{
    guest_thiscall(GUEST(const PageOwnerVtable, GUEST_U32(file_va))->give_back, file_va, 1, &piece_va);
}

/* 0x000DBEE0: close a resource file: the blocks loaded with it give their pages back, the last one first,
 * then the first piece it read, then the set that was in use ends. */
static void resource_file_close(uint32_t file_va)
{
    const ResourceDatabase *file = GUEST(const ResourceDatabase, file_va);
    const uint32_t set = file->sets_va[file->current_set];

    for (int32_t i = RESOURCE_LOADED_BLOCKS - 1; i >= 0; i--) {
        const uint32_t args[2] = { file->loaded_blocks[i], file_va };
        if (args[0] != FILE_NO_BLOCK)
            guest_thiscall(FILE_PIECE_GIVE_BACK_VA, set + FILE_SET_BODY, 2, args);
    }
    file_piece_give_back(file_va, file_piece_va(file_va, 0));
    guest_thiscall(FILE_SET_END_VA, set, 0, NULL);
}

/* thiscall, one argument it does not use; ret 4; four saved registers; no caller reads a result. The pages
 * go back through a method: resources_writes_decline. */
void resources_glue_file_close(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    resource_file_close(g_ecx);
    g_esp = entry;
    guest_return(4);
}

/* 0x000DBF40: open a resource file by name, in the set inside the file. Always answers 1. That the set's
 * address is not 0 is tested, which it never is (kept). */
static uint32_t resource_file_open(uint32_t file_va, uint32_t name_va)
{
    ResourceFile *file = GUEST(ResourceFile, file_va);
    const uint32_t set = file_va + (uint32_t)offsetof(ResourceFile, first_set);

    file->sets[0] = set;
    if (set)
        guest_thiscall(FILE_SET_OPEN_VA, set, 1, &name_va);
    file->state = FILE_STATE_OPENED;
    return FILE_STATE_OPENED;
}

/* thiscall (name); ret 4; one saved register; eax = 1. The set reads the name's text into tables of its own:
 * resources_writes_decline. */
void resources_glue_file_open(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = resource_file_open(g_ecx, name);
    g_esp = entry;
    guest_return(4);
}

/* What a file does next, by its state; the other states wait for something, or are the end. */
static uint32_t file_step_routine(uint32_t state)
{
    switch (state) {
    case 0x01: return 0x000DBF70u;
    case 0x04: return 0x000DBB20u;
    case 0x05: return 0x000DC8C0u;
    case 0x09: return 0x000DBB40u;
    case 0x0A: return 0x000DCA00u;
    case 0x0D: return 0x000DBB60u;
    case 0x0E: return 0x000DCAA0u;
    case 0x10: return 0x000DCB70u;
    default:   return 0;
    }
}

/* The end of a file, whether it was read or failed: the pieces it still has go back, the last one first,
 * and its first set ends and is forgotten wherever the file names it. */
static void file_finish(uint32_t file_va)
{
    ResourceFile *file = GUEST(ResourceFile, file_va);
    for (int32_t i = FILE_PIECES - 1; i >= 0; i--)
        if (file->pieces[i].pages)
            file_piece_give_back(file_va, file_piece_va(file_va, i));
    const uint32_t set = file->sets[0];
    guest_thiscall(FILE_SET_END_VA, set, 0, NULL);
    for (int32_t i = 0; i < 2; i++)
        if (file->sets[i] == set) {
            file->sets[i] = 0;
            break;
        }
    file->state = FILE_STATE_CLOSED;
}

/* 0x000DCC10: one step of loading a resource file. */
static void resource_file_step(uint32_t file_va)
{
    const uint32_t state = GUEST(const ResourceFile, file_va)->state;
    const uint32_t step = file_step_routine(state);

    if (step)
        guest_thiscall(step, file_va, 0, NULL);
    else if (state >= 0x12 && state <= 0x15)
        file_finish(file_va);
}

/* thiscall, plain ret; the steps are tail jumps; one saved register, and two more while the set ends; no
 * result. The steps ask for reads: resources_writes_decline. */
void resources_glue_file_step(void)
{
    resource_file_step(g_ecx);
    guest_return(0);
}

/* ---- the memory of the cache: pages, and who is on them ---- */
#define PAGE_POOL_INIT_VA    0x0019F250u     /* thiscall (page bytes, memory, bytes, bit map, its bytes) */
#define PAGE_POOL_FIND_VA    0x0019F310u     /* thiscall (pages, from the start: a byte): the first of a free run, or -1 */
#define PAGE_POOL_TAKE_VA    0x0019F390u     /* thiscall (bytes, from the start: a byte): their address, or 0 */
#define BLOCK_CONTENTS_VA    0x0019F410u     /* thiscall on the index: (block number) -> BlockContents */
#define UNPACK_BEGIN_VA      0x0019EC60u     /* thiscall on an Unpacking: (packed data): reads its two sizes */
#define UNPACK_INTO_VA       0x0019EDC0u     /* thiscall on an Unpacking: (memory) */
#define UNPACK_END_VA        0x0019ED90u     /* thiscall on an Unpacking */
#define CACHE_VTABLE         0x00234014u
#define CACHE_LINK_OFFSET    0x1Cu           /* where a block's link is */
#define PAGE_RUN_NONE        0xFFFFFFFFu
enum { CACHE_SOURCE_WORDS = 4, CACHE_IN_USE_TICKS = 2 };

typedef struct {
    int32_t  page_bytes;         /* +0x00  a power of two */
    int32_t  pages;              /* +0x04 */
    uint32_t memory;             /* +0x08 */
    int32_t  page_shift;         /* +0x0C */
    uint32_t page_mask;          /* +0x10  page_bytes - 1 */
    uint32_t bits;               /* +0x14  one for each page: it is taken */
} PagePool;
_Static_assert(sizeof(PagePool) == 0x18, "PagePool layout");

/* ResourceCache again, with the parts only its making and its memory touch. */
typedef struct {
    uint32_t      vtable;
    PagePool      pool;          /* +0x04 */
    uint32_t      manager;       /* +0x1C */
    uint32_t      zero_0x20, zero_0x24;
    int32_t       clock;         /* +0x28  not set when the cache is made (kept) */
    uint32_t      changes;       /* +0x2C  ResourceCache.waiters_told: counts blocks thrown out as well */
    uint8_t       byte_0x30, unknown_0x31[3];
    uint32_t      source[CACHE_SOURCE_WORDS];   /* +0x34 */
    IntrusiveList recent;        /* +0x44 */
    IntrusiveList wanted;        /* +0x58 */
    IntrusiveList list_0x6C;
    IntrusiveList filled;        /* +0x80  blocks whose data has just come */
    IntrusiveList list_0x94;
    IntrusiveList level;         /* +0xA8 */
} CacheParts;
_Static_assert(offsetof(CacheParts, manager) == offsetof(ResourceCache, manager), "CacheParts layout");
_Static_assert(offsetof(CacheParts, changes) == offsetof(ResourceCache, waiters_told), "CacheParts layout");
_Static_assert(offsetof(CacheParts, recent) == offsetof(ResourceCache, recent), "CacheParts layout");
_Static_assert(offsetof(CacheParts, filled) == 0x80, "CacheParts layout");
_Static_assert(offsetof(CacheParts, level) == offsetof(ResourceCache, level), "CacheParts layout");
_Static_assert(sizeof(CacheParts) == sizeof(ResourceCache), "CacheParts layout");

static uint32_t cache_pool_va(uint32_t cache_va) { return cache_va + (uint32_t)offsetof(CacheParts, pool); }

/* The numbers of the resources in one block; the entry table starts with its count, as the block table does. */
typedef struct { uint32_t count, resources[1]; } BlockContents;
typedef struct { uint32_t count; struct { ResourceHandle handle; } entries[1]; } HandleTable;
_Static_assert(sizeof(((HandleTable *)0)->entries[0]) == sizeof(ResourceEntry), "HandleTable layout");

/* Everybody who waits for, or uses, something in a block is told that it goes. */
typedef struct { uint32_t data_ready, data_gone; } BlockUserVtable;                        /* +0x04  () */
static void block_users_tell_gone(uint32_t contents_va, uint32_t entries_va)
{
    const BlockContents *contents = GUEST(const BlockContents, contents_va);
    for (uint32_t i = 0; i != contents->count; i++) {
        ResourceHandle *handle = &GUEST(HandleTable, entries_va)->entries[contents->resources[i]].handle;
        if (!handle->waiter)
            continue;
        guest_thiscall(GUEST(const BlockUserVtable, GUEST_U32(handle->waiter))->data_gone, handle->waiter, 0, NULL);
        handle->waiter = 0;
    }
}

/* Throw a block out of the cache: its users are told, it leaves the list it is on, and its pages go back,
 * unless it is one of those loaded with the level. `entries_slot`: an argument of the caller's, where the
 * original keeps the entry table's address. */
static void block_throw_out(uint32_t cache_va, uint32_t block_va, uint32_t list_va, uint32_t *entries_slot)
{
    CacheParts *cache = GUEST(CacheParts, cache_va);
    BlockState *block = GUEST(BlockState, block_va);
    const uint32_t database = guest_thiscall(BLOCK_DATABASE_VA, cache->manager, 1, &block_va);
    const ResourceDatabase *owner = GUEST(const ResourceDatabase, database);
    const uint32_t set = owner->sets_va[owner->current_set];
    const uint32_t index_va = GUEST(const ResourceSet, set)->index_va;
    const uint32_t first = GUEST(const ResourceIndex, index_va)->blocks_va + (uint32_t)offsetof(BlockTable, blocks);
    const uint32_t number = (uint32_t)((int32_t)(block_va - first) / (int32_t)sizeof(BlockState));

    const uint32_t contents_va = guest_thiscall(BLOCK_CONTENTS_VA, index_va, 1, &number);
    *entries_slot = GUEST(const ResourceIndex, GUEST(const ResourceSet, set)->index_va)->entries_va;
    block_users_tell_gone(contents_va, *entries_slot);
    block->used_at = 0;
    const uint32_t link = GUEST(const IntrusiveList, list_va)->link_offset + block_va;
    if (GUEST(const IntrusiveLink, link)->item && link != list_va)
        intrusive_unlink(list_va, block_va);
    block->state &= (uint16_t)~BLOCK_LIST;
    if (!(guest_thiscall(LEVEL_HAS_BLOCK_VA, cache->manager, 1, &number) & 0xFFu)) {
        const uint32_t args[2] = { number, cache_va };
        guest_thiscall(FILE_PIECE_GIVE_BACK_VA, set + FILE_SET_BODY, 2, args);
    }
    cache->changes++;
}

/* 0x000DDD00: throw a block out, unless it was used in the last two ticks. `force`: even then. Says whether
 * it went. */
static bool cache_block_drop(uint32_t cache_va, uint32_t block_va, uint32_t list_va, uint32_t *force_slot)
{
    const int32_t used_at = (int32_t)GUEST(const BlockState, block_va)->used_at;
    if (!(*force_slot & 0xFFu) && used_at >= GUEST(const CacheParts, cache_va)->clock - CACHE_IN_USE_TICKS)
        return false;
    block_throw_out(cache_va, block_va, list_va, force_slot);
    return true;
}

/* thiscall (block, the list it is on, force: a byte); ret 0xC; two locals and four saved registers; al. The
 * users are told through their own methods: resources_writes_decline. */
void resources_glue_cache_block_drop(void)
{
    const uint32_t entry = g_esp, block = guest_arg(0), list = guest_arg(1);
    g_esp = entry - 0x18u;
    const bool gone = cache_block_drop(g_ecx, block, list, GUEST(uint32_t, entry + 12u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (gone ? 1u : 0u);
    guest_return(12);
}

/* 0x000DDE30: make the cache of blocks: the memory it hands out by the page, whom it reads for, and its six
 * lists, all empty. */
typedef struct { uint32_t manager, page_bytes, memory, bytes, bits, bits_bytes, source; } CacheMaking;

static void cache_list_init(uint32_t list_va)
{
    IntrusiveList *list = GUEST(IntrusiveList, list_va);
    list->next = list_va;
    list->prev = list_va;
    list->unknown_0x08 = 0;
    list->link_offset = CACHE_LINK_OFFSET;
    list->count = 0;
}

static void resource_cache_construct(uint32_t cache_va, const CacheMaking *with)
{
    CacheParts *cache = GUEST(CacheParts, cache_va);
    const uint32_t pool[5] = { with->page_bytes, with->memory, with->bytes, with->bits, with->bits_bytes };

    guest_thiscall(PAGE_POOL_INIT_VA, cache_pool_va(cache_va), 5, pool);
    cache->manager = with->manager;
    cache->vtable = CACHE_VTABLE;
    cache->changes = 1;
    cache->zero_0x20 = 0;
    cache->zero_0x24 = 0;
    cache->byte_0x30 = 0;
    for (int i = 0; i < CACHE_SOURCE_WORDS; i++)
        cache->source[i] = GUEST(const uint32_t, with->source)[i];
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, recent));
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, wanted));
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, list_0x6C));
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, filled));
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, list_0x94));
    cache_list_init(cache_va + (uint32_t)offsetof(CacheParts, level));
}

/* thiscall, seven arguments; ret 0x1C; two saved registers; eax = the cache */
void resources_glue_cache_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const CacheMaking with = *GUEST(const CacheMaking, entry + 4u);
    g_esp = entry - 8u;
    resource_cache_construct(self, &with);
    g_esp = entry;
    g_eax = self;
    guest_return((uint32_t)sizeof(CacheMaking));
}

/* the cache itself, and its map of pages, which is cleared */
int resources_writes_cache_construct(GuestRange *out, int max)
{
    const CacheMaking *with = GUEST(const CacheMaking, g_esp + 4u);
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(CacheParts));
    return add_write_range(out, max, n, with->bits, with->bits_bytes);
}

/* 0x000DE040: make room for so many bytes in one piece: the blocks not used for the longest time go, until a
 * run of pages is free. Gives up at one used in the last two ticks, or when there is none left to throw out.
 * `bytes_slot`: the original's own argument, which it writes over. */
static bool cache_make_room(uint32_t cache_va, uint32_t *bytes_slot)
{
    const CacheParts *cache = GUEST(const CacheParts, cache_va);
    const uint32_t list_va = cache_va + (uint32_t)offsetof(CacheParts, recent);
    const uint32_t bytes = (cache->pool.page_mask + *bytes_slot) & ~cache->pool.page_mask;
    const uint32_t run[2] = { (uint32_t)((int32_t)bytes >> (cache->pool.page_shift & 31)), 1 };

    while (guest_thiscall(PAGE_POOL_FIND_VA, cache_pool_va(cache_va), 2, run) == PAGE_RUN_NONE) {
        if (!cache->recent.count)
            return false;
        const uint32_t last = cache->recent.prev;
        if (last == GUEST(const IntrusiveLink, cache->recent.next)->prev)
            continue;                        /* an empty list; it has just been counted, so never (kept) */
        const uint32_t block = GUEST(const IntrusiveLink, last)->item;
        if ((int32_t)GUEST(const BlockState, block)->used_at >= cache->clock - CACHE_IN_USE_TICKS)
            return false;
        block_throw_out(cache_va, block, list_va, bytes_slot);
    }
    return true;
}

/* thiscall (bytes); ret 4; four locals and four saved registers; al. resources_writes_decline, as above. */
void resources_glue_cache_make_room(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x20u;
    const bool made = cache_make_room(g_ecx, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (made ? 1u : 0u);
    guest_return(4);
}

/* 0x000DE580: unpack what a read brought into pages of the cache, and give each block it holds, one after the
 * other, its address there and the state of one that has just come. Says whether there was room. */
typedef struct { uint32_t packed, memory, bytes, packed_bytes; uint8_t own_memory, flag_0x11, unknown_0x12[2]; } Unpacking;
_Static_assert(sizeof(Unpacking) == 0x14, "Unpacking layout");
typedef struct { uint16_t count, blocks[1]; } BlocksRead;
typedef struct { uint8_t unknown_0x00[8]; int32_t bytes; } BlockSize;                      /* +0x08 of a BlockState */
typedef struct { uint32_t blocks_read, left; } UnpackSlots;                                /* the two arguments */
enum { BLOCK_FILLED_CLEARED = 0x36, BLOCK_ON_FILLED = 0x08 };
_Static_assert((BLOCK_FILLED_CLEARED | BLOCK_ON_FILLED) == BLOCK_LIST, "the bits that name the list");

/* `memory`: where the block's data is. Returns how much of it the block takes, whole pages. */
static uint32_t block_filled(uint32_t cache_va, uint32_t block_va, uint32_t memory)
{
    const PagePool *pool = &GUEST(const CacheParts, cache_va)->pool;
    BlockState *block = GUEST(BlockState, block_va);
    const int32_t bytes = (int32_t)(((uint32_t)GUEST(const BlockSize, block_va)->bytes + pool->page_mask) & ~pool->page_mask);
    const uint32_t taken = (uint32_t)(bytes >> (pool->page_shift & 31)) << (pool->page_shift & 31);

    block->base_va = memory;
    intrusive_append(cache_va + (uint32_t)offsetof(CacheParts, filled), block_va);
    block->state = (uint16_t)((block->state & ~BLOCK_FILLED_CLEARED) | BLOCK_ON_FILLED);
    return taken;
}

/* The second argument's slot becomes the original's count of the blocks left. */
static bool cache_blocks_unpack(uint32_t cache_va, UnpackSlots *slots, uint32_t unpacking_va)
{
    const uint32_t packed = slots->left;
    guest_thiscall(UNPACK_BEGIN_VA, unpacking_va, 1, &packed);
    const uint32_t wanted[2] = { GUEST(const Unpacking, unpacking_va)->bytes, 1 };
    uint32_t memory = guest_thiscall(PAGE_POOL_TAKE_VA, cache_pool_va(cache_va), 2, wanted);
    const bool room = memory != 0;

    if (room) {
        guest_thiscall(UNPACK_INTO_VA, unpacking_va, 1, &memory);
        const uint32_t manager = GUEST(const CacheParts, cache_va)->manager;
        const ResourceDatabase *level = GUEST(const ResourceDatabase, GUEST(const ResourceManager, manager)->level_va);
        const uint32_t first = block_table_va(level) + (uint32_t)offsetof(BlockTable, blocks);
        const BlocksRead *read = GUEST(const BlocksRead, slots->blocks_read);
        if (read->count) {
            slots->left = read->count;
            for (uint32_t i = 0; slots->left; i++, slots->left--)
                memory += block_filled(cache_va, first + read->blocks[i] * (uint32_t)sizeof(BlockState), memory);
        }
    }
    guest_thiscall(UNPACK_END_VA, unpacking_va, 0, NULL);
    return room;
}

/* thiscall (the blocks read, the packed data); ret 8; locals with the Unpacking at their top, four saved
 * registers; al. What it unpacks may be of any size: resources_writes_decline. */
void resources_glue_cache_blocks_unpack(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x2Cu;
    const bool room = cache_blocks_unpack(g_ecx, GUEST(UnpackSlots, entry + 4u), entry - (uint32_t)sizeof(Unpacking));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (room ? 1u : 0u);
    guest_return((uint32_t)sizeof(UnpackSlots));
}

/* 0x000E3200 (on the table at *0x00250EC4): forget what is kept under a key: the objects its lists name lose
 * a use each, and its record is freed. */
#define OBJECT_DROP_USE_VA     0x000E35F0u   /* thiscall on the maker: (object) */
#define KEYED_RECORD_END_VA    0x000FC870u   /* thiscall on the table inside a record */
#define KEYED_RECORD_START_VA  0x000FD110u   /* thiscall on the table inside a record: (places) */
typedef struct { uint32_t data; int32_t count; } SharedObjects;                            /* data: of objects */
typedef struct { uint32_t key, objects; } NamedObjects;                                    /* objects: SharedObjects * */
typedef struct { uint32_t data; int32_t count; } NamedObjectSets;                          /* data: of NamedObjects */
typedef struct {
    uint32_t        sets;        /* +0x00  NamedObjectSets *: what it was made from */
    uint32_t        origin;      /* +0x04  the caller's; what it is for is not known */
    MakerTableParts by_key;      /* +0x08  the same sets by their keys */
} ObjectSetRecord;
_Static_assert(sizeof(ObjectSetRecord) == 0x18, "ObjectSetRecord layout");

/* One use more (OBJECT_ADD_USE_VA) or less of every object of one set. */
static void object_set_uses(uint32_t sets_va, int32_t set, uint32_t routine)
{
    for (int32_t i = 0;; i++) {
        const uint32_t objects = GUEST(const NamedObjects, GUEST(const NamedObjectSets, sets_va)->data)[set].objects;
        if (i >= GUEST(const SharedObjects, objects)->count)
            return;
        const uint32_t object = GUEST(const uint32_t, GUEST(const SharedObjects, objects)->data)[i];
        guest_thiscall(routine, GUEST_U32(OBJECT_MAKER_PTR_VA), 1, &object);
    }
}

static void object_sets_forget(uint32_t table_va, uint32_t key_slot_va, uint32_t answer_va)
{
    const uint32_t find[2] = { answer_va, key_slot_va };
    guest_thiscall(RESOURCE_HASH_FIND_VA, table_va, 2, find);
    const uint32_t hit = GUEST_U32(answer_va);
    if (hit == RESOURCE_HASH_NOT_FOUND)
        return;
    const uint32_t sets = GUEST(const ObjectSetRecord, GUEST(const KeyValuePair, hit)->value)->sets;
    for (int32_t i = 0; i < GUEST(const NamedObjectSets, sets)->count; i++)
        object_set_uses(sets, i, OBJECT_DROP_USE_VA);
    const uint32_t record = GUEST(const KeyValuePair, hit)->value;
    if (record) {
        guest_thiscall(KEYED_RECORD_END_VA, record + (uint32_t)offsetof(ObjectSetRecord, by_key), 0, NULL);
        guest_thiscall(MAKER_FREE_VA, 0, 1, &record);
    }
    const uint32_t place = (uint32_t)((int32_t)(hit - GUEST(const MakerTableParts, table_va)->pairs) / (int32_t)sizeof(KeyValuePair));
    guest_thiscall(MAKER_PLACE_RELEASE_VA, table_va, 1, &place);
}

/* thiscall (key); ret 4; two locals, the answer the lower one, and four saved registers; no caller reads a
 * result. Objects that lose their last use are destroyed: resources_writes_decline. */
void resources_glue_object_sets_forget(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    object_sets_forget(g_ecx, entry + 4u, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E3080 (on the same table): keep the named sets of objects under a key: a use more of each object, and
 * a record with a table of the sets by their own keys. Nothing for no sets. A failed allocation is not tested
 * for afterwards, and a full table never ends the search for a place (both kept). */
typedef struct { uint32_t key, sets, origin; } ObjectSetSlots;                             /* the three arguments */

/* the first free place from a key's own: tested once before the search goes on to the next */
static void maker_table_put(uint32_t table_va, uint32_t key, uint32_t value)
{
    MakerTableParts *table = GUEST(MakerTableParts, table_va);
    uint32_t place = key & table->mask;
    while (!GUEST(const uint32_t, table->is_free)[place])
        place = (place + 1u) & table->mask;
    table->count++;
    GUEST(uint32_t, table->is_free)[place] = PLACE_TAKEN;
    const uint32_t pair_va = table->pairs + place * (uint32_t)sizeof(KeyValuePair);
    if (pair_va) {
        GUEST(KeyValuePair, pair_va)->key = key;
        GUEST(KeyValuePair, pair_va)->value = value;
    }
}

/* The last two slots are the original's: which set it is at, and the objects of the last one. */
static void object_sets_keep(uint32_t table_va, ObjectSetSlots *slots)
{
    const uint32_t sets = slots->sets, bytes = (uint32_t)sizeof(ObjectSetRecord);
    if (!GUEST(const NamedObjectSets, sets)->count)
        return;
    const uint32_t record = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    const uint32_t by_key = record + (uint32_t)offsetof(ObjectSetRecord, by_key);
    if (record) {
        GUEST(ObjectSetRecord, record)->sets = sets;
        GUEST(ObjectSetRecord, record)->origin = slots->origin;
        const uint32_t places = (uint32_t)GUEST(const NamedObjectSets, sets)->count;
        guest_thiscall(KEYED_RECORD_START_VA, by_key, 1, &places);
    }
    int32_t i = 0;
    for (slots->sets = 0; i < GUEST(const NamedObjectSets, sets)->count; slots->sets = (uint32_t)++i) {
        object_set_uses(sets, i, OBJECT_ADD_USE_VA);
        const NamedObjects *set = &GUEST(const NamedObjects, GUEST(const NamedObjectSets, sets)->data)[i];
        slots->origin = set->objects;
        maker_table_put(by_key, set->key, slots->origin);
    }
    maker_table_put(table_va, slots->key, record);
}

/* thiscall, three arguments; ret 0xC; one local and four saved registers; no caller reads a result */
void resources_glue_object_sets_keep(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    object_sets_keep(g_ecx, GUEST(ObjectSetSlots, entry + 4u));
    g_esp = entry;
    guest_return((uint32_t)sizeof(ObjectSetSlots));
}

/* The last two arguments, the record with its table's two blocks (the table holds a power of two of places, at
 * least one a set), a use more in the record of each object, and the place in the table. -1 for an object the
 * maker has no record of yet, which 0x000E37E0 makes then, and when an allocation would be refused. */
int resources_writes_object_sets_keep(GuestRange *out, int max)
{
    const ObjectSetSlots *slots = GUEST(const ObjectSetSlots, g_esp + 4u);
    const NamedObjectSets *sets = GUEST(const NamedObjectSets, slots->sets);
    const uint32_t copies_va = GUEST_U32(OBJECT_MAKER_PTR_VA) + (uint32_t)offsetof(ObjectMaker, copies);
    const uint32_t count = (uint32_t)sets->count;
    uint32_t bytes[3] = { sizeof(ObjectSetRecord), 0, 0 }, made[3];
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(ObjectSetSlots));

    if (!count)
        return n;
    if (sets->count < 0)
        return -1;
    const uint32_t places = (count & (count - 1u)) ? 2u << highest_bit(count) : count;
    bytes[1] = places * (uint32_t)sizeof(KeyValuePair);
    bytes[2] = places * (uint32_t)sizeof(uint32_t);
    n = memory_alloc_run_writes(out, max, n, bytes, 3, made);
    if (n < 0 || !made[0] || !made[1] || !made[2])
        return -1;
    for (uint32_t i = 0; i < count; i++) {
        const SharedObjects *objects = GUEST(const SharedObjects, GUEST(const NamedObjects, sets->data)[i].objects);
        for (int32_t k = 0; k < objects->count; k++) {
            const uint32_t object = GUEST(const uint32_t, objects->data)[k];
            const uint32_t record = object ? maker_table_value(copies_va, object) : 0;
            if (object && !record)
                return -1;
            if (object)
                n = add_write_range(out, max, n, record + (uint32_t)offsetof(CopyRecord, uses), sizeof(uint16_t));
        }
    }
    return maker_insert_ranges(out, max, n, g_ecx, slots->key);
}

/* 0x000E6AC0, 0x000E8BD0: the headers the graphics library wants in front of vertices and indices that were
 * loaded in place: each is made on the heap, over the pointer to the data itself. */
#define HEADER_FILL_VA        0x000D51D0u    /* registers: memory, byte; (bytes) */
#define RESOURCE_REGISTER_VA  0x001DD4C0u    /* (header, base): D3DResource_Register */
#define VERTEX_BUFFER_HEADER  0x00000001u    /* one reference */
#define INDEX_BUFFER_HEADER   0x00010001u    /* one reference, and the kind */
typedef struct { uint32_t common, data, lock; } BufferHeader;
_Static_assert(sizeof(BufferHeader) == 12, "BufferHeader layout");

/* A cleared header, whose address goes in the slot; the slot is read again before each use. */
static void buffer_header_make(uint32_t *slot, uint32_t common)
{
    const uint32_t bytes = (uint32_t)sizeof(BufferHeader);
    *slot = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    guest_call(HEADER_FILL_VA, *slot, 0, 1, &bytes);
    GUEST(BufferHeader, *slot)->common = common;
}

static void vertex_buffer_make(uint32_t *slot, uint32_t vertices)
{
    buffer_header_make(slot, VERTEX_BUFFER_HEADER);
    const uint32_t args[2] = { *slot, vertices };
    guest_thiscall(RESOURCE_REGISTER_VA, 0, 2, args);
}

static void index_buffer_make(uint32_t *slot, uint32_t indices)
{
    buffer_header_make(slot, INDEX_BUFFER_HEADER);
    GUEST(BufferHeader, *slot)->data = indices;
}

typedef struct { uint32_t vertices, colours, indices; uint8_t unknown_0x0C[0x14]; } LoadedMeshPart;       /* colours: may be 0 */
_Static_assert(sizeof(LoadedMeshPart) == 0x20, "LoadedMeshPart layout");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t parts; int32_t count; } LoadedMesh;  /* +0x4C */
_Static_assert(offsetof(LoadedMesh, parts) == 0x4C, "LoadedMesh layout");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t vertices, indices; } LoadedPlants;   /* +0x4C */
_Static_assert(offsetof(LoadedPlants, vertices) == 0x4C, "LoadedPlants layout");

/* 0x000E6AC0: for every part of a mesh. */
static void mesh_buffers_make(const LoadedMesh *mesh)
{
    for (int32_t i = 0; i < mesh->count; i++) {
        LoadedMeshPart *part = &GUEST(LoadedMeshPart, mesh->parts)[i];
        vertex_buffer_make(&part->vertices, part->vertices);
        index_buffer_make(&part->indices, part->indices);
        if (part->colours)
            vertex_buffer_make(&part->colours, part->colours);
    }
}

/* thiscall, plain ret; one local and four saved registers; the callers (0x000E6C90, 0x000E6DF0) read no
 * result. Heap blocks for any number of parts: resources_writes_decline. */
void resources_glue_mesh_buffers_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    mesh_buffers_make(GUEST(const LoadedMesh, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000E8BD0: for a patch of plants, from the data the caller names. */
static void plants_buffers_make(LoadedPlants *plants, uint32_t vertices, uint32_t indices)
{
    vertex_buffer_make(&plants->vertices, vertices);
    index_buffer_make(&plants->indices, indices);
}

/* thiscall (vertices, indices); ret 8; one saved register; its caller reads no result */
void resources_glue_plants_buffers_make(void)
{
    const uint32_t entry = g_esp, vertices = guest_arg(0), indices = guest_arg(1);
    g_esp = entry - 4u;
    plants_buffers_make(GUEST(LoadedPlants, g_ecx), vertices, indices);
    g_esp = entry;
    guest_return(8);
}

/* the two pointers and the two headers */
int resources_writes_plants_buffers_make(GuestRange *out, int max)
{
    static const uint32_t bytes[2] = { sizeof(BufferHeader), sizeof(BufferHeader) };
    uint32_t made[2];
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(LoadedPlants, vertices), 2u * (uint32_t)sizeof(uint32_t));
    return memory_alloc_run_writes(out, max, n, bytes, 2, made);
}


/* 0x00069810: read what a script asks a spawner for, from a table of six values or more on top of its stack, into a
 * record, one reader for each part. How many are due depends on what is to come: for one kind (D3C99DBD) what
 * spawner_due says, for another (D8A9DD1B) 1 with a number of its own, else 1. False when a part is not as it should
 * be, or nothing is due. */
#define SCRIPT_STACK_TOP_VA      0x001390A0u /* these four: thiscall on the script: () -> index */
#define SCRIPT_COUNT_VA          0x00139290u /* (index) -> how many the table there has */
#define SCRIPT_PUSH_NOTHING_VA   0x001390F0u /* () */
#define SCRIPT_DROP_TOP_VA       0x001392C0u /* () */
#define REQUEST_READ_WHAT_VA     0x000696C0u /* these six: thiscall on the spawner: (script, index, out) -> al */
#define REQUEST_READ_0x04_VA     0x00068FE0u
#define REQUEST_READ_0x08_VA     0x00069060u
#define REQUEST_READ_PAIR_VA     0x000692A0u
#define REQUEST_READ_0x28_VA     0x000693B0u
#define REQUEST_READ_REST_VA     0x00069100u
#define REQUEST_CONFIG_VA        0x00111540u /* thiscall on a resource -> what it stands for: variant_set_pick */
#define SPAWNER_DUE_VA           0x00069590u /* thiscall on the spawner: (config) */
#define CONFIG_OF_TABLE          0xD3C99DBDu
#define CONFIG_WITH_NUMBER       0xD8A9DD1Bu
enum { REQUEST_VALUES_LEAST = 6 };
typedef struct {
    uint32_t what;               /* +0x00  a resource */
    uint32_t unknown_0x04, unknown_0x08;
    uint32_t due;                /* +0x0C */
    uint32_t unknown_0x10[2], unknown_0x18[4], unknown_0x28;
    uint32_t is_plain;           /* +0x2C  of neither kind */
    uint32_t number;             /* +0x30  of CONFIG_WITH_NUMBER only */
    uint32_t rest;               /* +0x34  the first of what is read last */
} SpawnRequest;
_Static_assert(offsetof(SpawnRequest, unknown_0x18) == 0x18, "SpawnRequest layout");
_Static_assert(offsetof(SpawnRequest, unknown_0x28) == 0x28, "SpawnRequest layout");
_Static_assert(offsetof(SpawnRequest, rest) == 0x34, "SpawnRequest layout");
typedef struct { uint32_t id; uint8_t unknown_0x004[0x488]; uint32_t number; } SpawnConfig;     /* +0x48C */
_Static_assert(offsetof(SpawnConfig, number) == 0x48C, "SpawnConfig layout");

static bool spawn_request_read_parts(uint32_t spawner, uint32_t script, uint32_t table, uint32_t request)
{
    static const struct { uint32_t routine, to; } parts[] = {
        { REQUEST_READ_WHAT_VA, offsetof(SpawnRequest, what) },
        { REQUEST_READ_0x04_VA, offsetof(SpawnRequest, unknown_0x04) },
        { REQUEST_READ_0x08_VA, offsetof(SpawnRequest, unknown_0x08) },
        { REQUEST_READ_PAIR_VA, offsetof(SpawnRequest, unknown_0x10) },
        { REQUEST_READ_PAIR_VA, offsetof(SpawnRequest, unknown_0x18) },
        { REQUEST_READ_0x28_VA, offsetof(SpawnRequest, unknown_0x28) },
    };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        const uint32_t arguments[3] = { script, table, request + parts[i].to };
        if (!(guest_thiscall(parts[i].routine, spawner, 3, arguments) & 0xFFu))
            return false;
    }
    return true;
}

static uint32_t spawn_request_config(const SpawnRequest *request)
{
    return guest_thiscall(REQUEST_CONFIG_VA, request->what, 0, NULL);
}

static void spawn_request_count(uint32_t spawner, SpawnRequest *request)
{
    const uint32_t id = GUEST(const SpawnConfig, spawn_request_config(request))->id;
    if (id == CONFIG_OF_TABLE) {
        const uint32_t config = spawn_request_config(request);
        const uint32_t due = guest_thiscall(SPAWNER_DUE_VA, spawner, 1, &config);
        request->is_plain = 0;
        request->due = due;
    } else if (id == CONFIG_WITH_NUMBER) {
        const uint32_t config = spawn_request_config(request);
        request->due = 1;
        request->is_plain = 0;
        request->number = GUEST(const SpawnConfig, config)->number;
    } else {
        request->is_plain = 1;
        request->due = 1;
    }
}

static bool spawn_request_read(uint32_t spawner, uint32_t script, uint32_t request_va)
{
    SpawnRequest *request = GUEST(SpawnRequest, request_va);
    const uint32_t table = guest_thiscall(SCRIPT_STACK_TOP_VA, script, 0, NULL);
    bool is_due = false;
    if ((int32_t)guest_thiscall(SCRIPT_COUNT_VA, script, 1, &table) < REQUEST_VALUES_LEAST)
        return false;
    guest_thiscall(SCRIPT_PUSH_NOTHING_VA, script, 0, NULL);
    if (spawn_request_read_parts(spawner, script, table, request_va)) {
        const uint32_t rest[3] = { script, table, request_va + (uint32_t)offsetof(SpawnRequest, rest) };
        spawn_request_count(spawner, request);
        guest_thiscall(REQUEST_READ_REST_VA, spawner, 3, rest);
        is_due = request->due != 0;
    }
    guest_thiscall(SCRIPT_DROP_TOP_VA, script, 0, NULL);
    return is_due;
}

/* thiscall (script, record), ret 8; al; one word of locals and four saved registers. The script's stack moves and may
 * grow: resources_writes_decline. */
void resources_glue_spawn_request_read(void)
{
    const uint32_t entry = g_esp, script = guest_arg(0), request = guest_arg(1);
    g_esp = entry - 20u;
    g_eax = spawn_request_read(g_ecx, script, request) ? 1u : 0u;
    g_esp = entry;
    guest_return(8);
}


/* 0x000DDFC0: empty the cache: every block on the lists of recently used ones and of the level's is thrown
 * out (its waiters are told), and what was still to be read is forgotten. */
#define BLOCK_THROW_OUT_VA   0x000DDD00u     /* thiscall (block, the list it is on, even if used just now: a byte) */
#define WANTED_ERASE_VA      0x000FACE0u     /* thiscall on the list (where the end goes, first, end) */

static void cache_list_throw_out(uint32_t cache_va, uint32_t list_va)
{
    for (uint32_t link = GUEST(const IntrusiveList, list_va)->next; link != list_va;) {
        const uint32_t arguments[3] = { GUEST(const IntrusiveLink, link)->item, list_va, 1 };
        link = GUEST(const IntrusiveLink, link)->next;
        guest_thiscall(BLOCK_THROW_OUT_VA, cache_va, 3, arguments);
    }
}

static void cache_throw_out_all(uint32_t cache_va, uint32_t end_va)
{
    const uint32_t wanted = cache_va + (uint32_t)offsetof(ResourceCache, wanted);
    cache_list_throw_out(cache_va, cache_va + (uint32_t)offsetof(ResourceCache, recent));
    cache_list_throw_out(cache_va, cache_va + (uint32_t)offsetof(ResourceCache, level));
    const uint32_t erase[3] = { end_va, GUEST(const IntrusiveList, wanted)->next, wanted };
    guest_thiscall(WANTED_ERASE_VA, wanted, 3, erase);
    GUEST(ResourceCache, cache_va)->waiters_told = 1;
}

/* thiscall; plain ret; a local above three saved registers; 0x000DC510 reads no result. The users are told
 * through their own methods: resources_writes_decline. */
void resources_glue_cache_throw_out_all(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    cache_throw_out_all(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x000DE1E0: ask for a block to be read into the cache: pages for it as it is stored, and for a packed one
 * also a block of the current allocator to read it into. The two records say what was taken; when the file
 * thread has no room for the question both are given back and cleared. */
#define CACHE_MAKE_ROOM_VA    0x000DE040u    /* thiscall (bytes) -> al: is there a piece that large, now? */
#define CACHE_PAGES_TAKE_VA   0x0019F390u    /* thiscall on the pages (bytes, 1) -> address or 0 */
#define CACHE_PAGES_GIVE_VA   0x0019F2B0u    /* thiscall on the pages (address, bytes) */
#define CACHE_FILE_OF_VA      0x000DB290u    /* thiscall on the manager (block): the package file it is in */
#define CACHE_ALLOCATOR_VA    0x000D8110u    /* () -> the current allocator */
#define CACHE_READ_ASK_VA     0x000DD540u    /* thiscall on the file thread, 7 arguments -> al */
enum { CACHE_PAGES = 4, READ_ENDED_TOLD = 8, UNPACK_ALIGNMENT = 0x80, BLOCK_BYTES_SHIFT = 3 };
typedef struct { uint32_t size_and_flags, place, stored_size; } StoredBlock;                  /* as in globals.c */
typedef struct { uint32_t address, bytes, address_again, bytes_again; } CacheRoom;
typedef struct { uint32_t unknown_0x00, take, give; } CurrentAllocatorClass;                  /* (bytes, alignment); (address) */
typedef struct { uint8_t unknown_0x0000[0x1A14]; uint32_t file_thread; } FileThreadOwner;     /* +0x1A14 */
typedef struct { uint32_t block, index, pages_out, unpack_out; } CacheReadArguments;
_Static_assert(offsetof(FileThreadOwner, file_thread) == 0x1A14, "FileThreadOwner layout");

static CacheRoom cache_room(uint32_t address, uint32_t bytes) { return (CacheRoom){ address, bytes, address, bytes }; }
static uint32_t whole_16(uint32_t bytes) { return (bytes + 15u) & ~15u; }

static uint32_t cache_ask_read(const ResourceCache *cache, const StoredBlock *block, uint32_t number, uint32_t file,
                               uint32_t to, uint32_t room)
{
    const ResourceManager *manager = GUEST(const ResourceManager, cache->manager);
    const uint32_t ask[7] = { file, to, room, block->place, block->size_and_flags >> BLOCK_BYTES_SHIFT,
                              manager->level_va ? manager->level_va + READ_ENDED_TOLD : 0, number };
    return guest_thiscall(CACHE_READ_ASK_VA, GUEST(const FileThreadOwner, cache->manager)->file_thread, 7, ask);
}

/* `slots`: the arguments' places, three of which the original uses again. */
static bool cache_read_block(uint32_t cache_va, CacheReadArguments *slots)
{
    const ResourceCache *cache = GUEST(const ResourceCache, cache_va);
    const uint32_t block_va = slots->block, pages_va = cache_va + CACHE_PAGES;
    const StoredBlock *block = GUEST(const StoredBlock, block_va);
    CacheRoom *pages = GUEST(CacheRoom, slots->pages_out), *unpack = GUEST(CacheRoom, slots->unpack_out);

    *pages = cache_room(0, 0);
    *unpack = cache_room(0, 0);
    const uint32_t file = slots->block = guest_thiscall(CACHE_FILE_OF_VA, cache->manager, 1, &block_va);
    const uint32_t stored = whole_16(block->stored_size), bytes = block->size_and_flags >> BLOCK_BYTES_SHIFT;
    const uint32_t room = slots->pages_out = bytes == block->stored_size ? stored : whole_16(bytes);
    if (!(uint8_t)guest_thiscall(CACHE_MAKE_ROOM_VA, cache_va, 1, &stored))
        return false;
    const uint32_t take[2] = { stored, 1 };
    const uint32_t address = guest_thiscall(CACHE_PAGES_TAKE_VA, pages_va, 2, take);
    if (!address)
        return false;
    *pages = cache_room(address, stored);
    slots->unpack_out = address;
    if (block->size_and_flags >> BLOCK_BYTES_SHIFT != block->stored_size) {
        const uint32_t allocator = guest_call(CACHE_ALLOCATOR_VA, 0, 0, 0, NULL), want[2] = { room, UNPACK_ALIGNMENT };
        const uint32_t piece = guest_thiscall(GUEST(const CurrentAllocatorClass, GUEST_U32(allocator))->take, allocator, 2, want);
        *unpack = cache_room(piece, room);
        slots->unpack_out = piece;
    }
    const uint32_t first = GUEST(const ResourceIndex, slots->index)->blocks_va + (uint32_t)offsetof(BlockTable, blocks);
    const uint32_t number = (uint32_t)((int32_t)(block_va - first) / (int32_t)sizeof(BlockState));
    if ((uint8_t)cache_ask_read(cache, block, number, file, slots->unpack_out, room))
        return true;

    const uint32_t piece = slots->pages_out = unpack->address_again;
    if (piece) {
        const uint32_t allocator = guest_call(CACHE_ALLOCATOR_VA, 0, 0, 0, NULL);
        guest_thiscall(GUEST(const CurrentAllocatorClass, GUEST_U32(allocator))->give, allocator, 1, &piece);
        *unpack = cache_room(0, 0);
    }
    if (pages->address_again) {
        const uint32_t give[2] = { address, stored };
        guest_thiscall(CACHE_PAGES_GIVE_VA, pages_va, 2, give);
        *pages = cache_room(0, 0);
    }
    return false;
}

/* thiscall (block, its package's index, two records out); ret 16; al; three locals above four saved
 * registers. Making room throws other blocks out, whose users are told: resources_writes_decline. */
void resources_glue_cache_read_block(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    const bool asked = cache_read_block(g_ecx, GUEST(CacheReadArguments, entry + 4u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | asked;
    guest_return(16);
}

/* ---- models loading themselves, and told that their vertices have come ---- */

#define MODEL_FREE_VA            0x0006B710u /* (block) */
#define PLACED_LIST_LOAD_VA      0x000E7860u /* thiscall (resource): placed_list_load */
#define PLACED_LIST_DESTROY_VA   0x000E7830u /* thiscall () */
#define SHARED_OBJECT_RELEASE_VA 0x000E35F0u /* thiscall on the object maker (object): one use less */
#define MODEL_NAMES_VA           0x00250EC4u /* -> the table of the models there are, by name */
#define MODEL_NAME_ADD_VA        0x000E3080u /* thiscall on that (name, three words, count) */
#define MODEL_NAME_REMOVE_VA     0x000E3200u /* thiscall on that (name) */

/* 0x000E6DF0, 0x000F07F0, 0x000F0CE0 (the first slots of the vtables that a mesh, a layered ground mesh and a
 * skinned mesh have at +0x1C): the data asked for have come: note where they are, and make the buffers in them
 * Direct3D's. */
#define MESH_BUFFERS_MAKE_VA     0x000E6AC0u /* all: thiscall on the whole object () */
#define GROUND_BUFFERS_MAKE_VA   0x000F06D0u
#define SKIN_BUFFERS_MAKE_VA     0x000F09A0u
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t waiter_vtable; uint8_t unknown_0x20[4]; uint32_t parts; } SkinWaiting;   /* +0x24 */
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t resource, sheets; } GroundWaiting;  /* +0x34 a handle, +0x38 */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t parts; } MeshWaiting;               /* +0x4C */
_Static_assert(offsetof(SkinWaiting, parts) == 0x24, "SkinWaiting layout");
_Static_assert(offsetof(GroundWaiting, sheets) == 0x38, "GroundWaiting layout");
_Static_assert(offsetof(MeshWaiting, parts) == 0x4C, "MeshWaiting layout");

static uint32_t object_of_waiter(uint32_t waiter_va) { return waiter_va - (uint32_t)offsetof(SkinWaiting, waiter_vtable); }

static void mesh_data_ready(uint32_t mesh_va, uint32_t data)
{
    GUEST(MeshWaiting, mesh_va)->parts = data;
    guest_thiscall(MESH_BUFFERS_MAKE_VA, mesh_va, 0, NULL);
}

static void ground_data_ready(uint32_t ground_va, uint32_t data)
{
    GUEST(GroundWaiting, ground_va)->sheets = data;
    guest_thiscall(GROUND_BUFFERS_MAKE_VA, ground_va, 0, NULL);
}

static void skin_data_ready(uint32_t skin_va, uint32_t data)
{
    GUEST(SkinWaiting, skin_va)->parts = data;
    guest_thiscall(SKIN_BUFFERS_MAKE_VA, skin_va, 0, NULL);
}

/* all three: thiscall on the part at +0x1C (data); ret 4; no saved registers; resource_touch, which tells them,
 * reads no result. As many small blocks are allocated as there are parts: resources_writes_decline, as for the
 * rest of this section. */
void resources_glue_mesh_data_ready(void)
{
    mesh_data_ready(object_of_waiter(g_ecx), guest_arg(0));
    guest_return(4);
}

void resources_glue_ground_data_ready(void)
{
    ground_data_ready(object_of_waiter(g_ecx), guest_arg(0));
    guest_return(4);
}

void resources_glue_skin_data_ready(void)
{
    skin_data_ready(object_of_waiter(g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x000E8C40 (slot +0x04 of the vtable 0x002340C8): load a patch of swaying plants (PlantPatch in draw.c). */
#define PLANT_KIND_LOAD_VA       0x000E8520u /* thiscall (resource): the list of places, the material, the sway */
#define PLANT_BUFFERS_MAKE_VA    0x000E8BD0u /* thiscall (vertices, indices) */
typedef struct {
    uint8_t  unknown_0x00[0xC0];
    uint32_t plant_count, plants;            /* +0xC0 */
    uint16_t vertex_count, index_count;      /* +0xC8 */
    uint32_t vertices, indices;              /* +0xCC */
    uint32_t words_0xD4[4];                  /* +0xD4 */
} PlantPatchResource;
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t plant_count, plants;            /* +0x44 */
    uint8_t  unknown_0x4C[8];
    uint16_t index_count, vertex_count;      /* +0x54 */
    uint8_t  unknown_0x58[0x10];
    uint32_t words_0x68[4];                  /* +0x68 */
} LoadedPlantPatch;
_Static_assert(offsetof(PlantPatchResource, words_0xD4) == 0xD4, "PlantPatchResource layout");
_Static_assert(offsetof(LoadedPlantPatch, index_count) == 0x54, "LoadedPlantPatch layout");
_Static_assert(offsetof(LoadedPlantPatch, words_0x68) == 0x68, "LoadedPlantPatch layout");

static void plant_patch_load(uint32_t patch_va, uint32_t resource_va)
{
    LoadedPlantPatch *patch = GUEST(LoadedPlantPatch, patch_va);
    const PlantPatchResource *resource = GUEST(const PlantPatchResource, resource_va);

    guest_thiscall(PLANT_KIND_LOAD_VA, patch_va, 1, &resource_va);
    patch->plant_count = resource->plant_count;
    patch->plants = resource->plants;
    const uint32_t buffers[2] = { resource->vertices, resource->indices };
    guest_thiscall(PLANT_BUFFERS_MAKE_VA, patch_va, 2, buffers);
    memcpy(patch->words_0x68, resource->words_0xD4, sizeof patch->words_0x68);
    patch->vertex_count = resource->vertex_count;
    patch->index_count = resource->index_count;
}

/* thiscall (resource); ret 4; two saved registers; no result is read (as for the other loads above) */
void resources_glue_plant_patch_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    plant_patch_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* 0x000F0750 (slot +0x04 of the vtable 0x002341E4): load a layered ground mesh: its materials, then its sheets,
 * which may still have to be read: the handle is kept to ask for them with. */
#define GROUND_MATERIALS_LOAD_VA 0x000F0490u /* thiscall (resource) */
#define RESOURCE_MANAGER_GET_VA  0x000DAAF0u /* () -> the resource manager */
#define GROUND_SHEETS_TYPE       0x5EE233E1u /* type CRC; the word is not known */
typedef struct { uint8_t unknown_0x00[0xC4]; uint32_t sheets_name; } GroundResource;      /* +0xC4 */
_Static_assert(offsetof(GroundResource, sheets_name) == 0xC4, "GroundResource layout");

static void ground_load(uint32_t ground_va, uint32_t resource_va)
{
    GroundWaiting *ground = GUEST(GroundWaiting, ground_va);
    const GroundResource *resource = GUEST(const GroundResource, resource_va);

    guest_thiscall(GROUND_MATERIALS_LOAD_VA, ground_va, 1, &resource_va);
    const uint32_t wanted[2] = { resource->sheets_name, GROUND_SHEETS_TYPE };
    uint32_t manager = guest_call(RESOURCE_MANAGER_GET_VA, 0, 0, 0, NULL);
    ground->resource = guest_thiscall(GUEST(const HandleFinderVtable, GUEST_U32(manager))->find_handle, manager, 2, wanted);
    manager = guest_call(RESOURCE_MANAGER_GET_VA, 0, 0, 0, NULL);
    const uint32_t wanted_again[2] = { resource->sheets_name, GROUND_SHEETS_TYPE };
    ground->sheets = guest_thiscall(GUEST(const ResourceManagerVtable, GUEST_U32(manager))->find, manager, 2, wanted_again);
    if (ground->sheets)
        guest_thiscall(GROUND_BUFFERS_MAKE_VA, ground_va, 0, NULL);
}

/* thiscall (resource); ret 4; two saved registers; no result is read */
void resources_glue_ground_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    ground_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* The model with materials that others are built on (vtable 0x0023481C, and 0x00234814 for its part at +0x1C). */
#define MATERIAL_MODEL_VTABLE        0x0023481Cu
#define MATERIAL_MODEL_WAITER_VTABLE 0x00234814u
#define MATERIAL_MODEL_LOADED        0x08u
typedef struct { uint32_t block, count; } OwnedRun;
typedef struct {
    uint32_t vtable, name;
    uint8_t  unknown_0x08[0x10];
    uint8_t  flags;              /* +0x18 */
    uint8_t  unknown_0x19[3];
    uint32_t waiter_vtable;      /* +0x1C */
    OwnedRun runs[3];            /* +0x20 */
    uint32_t word_0x38;
    uint32_t materials;          /* +0x3C  shared objects */
    int32_t  material_count;     /* +0x40 */
    uint32_t state;              /* +0x44  the first state of an object drawn with it */
} MaterialModel;
_Static_assert(offsetof(MaterialModel, runs) == 0x20, "MaterialModel layout");
_Static_assert(offsetof(MaterialModel, state) == 0x44, "MaterialModel layout");
typedef struct {
    uint8_t  unknown_0x00[0xB4];
    uint32_t words_0xB4[2];
    uint32_t word_0xBC;
    uint32_t materials;          /* +0xC0  resources */
    int32_t  material_count;     /* +0xC4 */
    uint32_t word_0xC8, unknown_0xCC;
    OwnedRun runs[3];            /* +0xD0  in the model's order */
    uint32_t state;              /* +0xE8  a resource */
} MaterialModelResource;
_Static_assert(offsetof(MaterialModelResource, runs) == 0xD0, "MaterialModelResource layout");
_Static_assert(offsetof(MaterialModelResource, state) == 0xE8, "MaterialModelResource layout");

/* 0x000F39B0: destroy one: the materials are given back, its name leaves the table, then what it is based on. */
static void material_model_destroy(uint32_t model_va)
{
    MaterialModel *model = GUEST(MaterialModel, model_va);

    model->vtable = MATERIAL_MODEL_VTABLE;
    model->waiter_vtable = MATERIAL_MODEL_WAITER_VTABLE;
    for (int32_t i = 0; i < model->material_count; i++) {
        const uint32_t material = GUEST(const uint32_t, model->materials)[i];
        guest_thiscall(SHARED_OBJECT_RELEASE_VA, GUEST_U32(RESOURCE_MAKER_GLOBAL_VA), 1, &material);
    }
    const uint32_t materials = model->materials;
    if (materials)
        guest_thiscall(MODEL_FREE_VA, 0, 1, &materials);
    model->materials = 0;
    model->material_count = 0;
    const uint32_t name = model->name;
    guest_thiscall(MODEL_NAME_REMOVE_VA, GUEST_U32(MODEL_NAMES_VA), 1, &name);
    guest_thiscall(PLACED_LIST_DESTROY_VA, model_va, 0, NULL);
}

/* thiscall, no arguments; plain ret, by a tail jump; two saved registers; its caller (0x000E6C20) reads no result */
void resources_glue_material_model_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    material_model_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F3A20 (slot +0x04 of the same vtable; also called by 0x000E6C90): load one. The three runs were the
 * resource's allocations and are the model's from now on. */
static void owned_run_replace(OwnedRun *run, const OwnedRun *with)
{
    const uint32_t old = run->block;
    if (old)
        guest_thiscall(MODEL_FREE_VA, 0, 1, &old);
    *run = *with;
}

static void material_model_load(uint32_t model_va, uint32_t resource_va)
{
    MaterialModel *model = GUEST(MaterialModel, model_va);
    const MaterialModelResource *resource = GUEST(const MaterialModelResource, resource_va);

    guest_thiscall(PLACED_LIST_LOAD_VA, model_va, 1, &resource_va);
    const int32_t count = resource->material_count;
    const uint32_t bytes = (uint32_t)count * (uint32_t)sizeof(uint32_t);
    model->materials = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    model->material_count = count;
    for (int32_t i = 0; i < model->material_count; i++) {
        uint32_t *kept = &GUEST(uint32_t, model->materials)[i];
        const uint32_t material = GUEST(const uint32_t, resource->materials)[i];
        *kept = guest_thiscall(OBJECT_ADD_USE_VA, GUEST_U32(RESOURCE_MAKER_GLOBAL_VA), 1, &material);
    }
    owned_run_replace(&model->runs[0], &resource->runs[0]);
    owned_run_replace(&model->runs[2], &resource->runs[2]);
    owned_run_replace(&model->runs[1], &resource->runs[1]);
    model->flags |= MATERIAL_MODEL_LOADED;
    model->word_0x38 = resource->word_0xC8;
    const uint32_t entry[3] = { model->name, resource_va + (uint32_t)offsetof(MaterialModelResource, words_0xB4), resource->word_0xBC };
    guest_thiscall(MODEL_NAME_ADD_VA, GUEST_U32(MODEL_NAMES_VA), 3, entry);
    model->state = shared_object_get(resource->state);
}

/* thiscall (resource); ret 4; four saved registers; no result is read */
void resources_glue_material_model_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 16u;
    material_model_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* 0x000F59E0 (slot +0x04 of the vtable 0x00234B8C): load an object that draws a model in a node of its own, not
 * hung anywhere: the model, the node, and the light it is in: one of two of the scene's, by a flag of the model.
 * Without its model the title object is asked about the resource instead. A refused allocation of the node is
 * not tested (kept). */
#define HOLDER_LOAD_VA           0x000E7990u /* thiscall (resource) */
#define DRAWN_NODE_CONSTRUCT_VA  0x000E2300u /* thiscall () */
#define DRAWN_NODE_PLACE_VA      0x000E2630u /* thiscall () */
#define RESOURCE_ASK_TITLE_VA    0x000E5850u /* thiscall on the resource () */
#define GRAPHICS_CAMERA_VA       0x00250E60u /* -> the shared camera */
#define NODE_MODEL_IS_GROUND     0x04u       /* lit by the light the ground is */
#define DRAWN_NODE_FLAG_0x20     0x20u
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t resource, unknown_0x24, node, model; } ModelInNode;   /* +0x20 */
typedef struct { uint8_t unknown_0x000[0x124]; uint32_t model; } ModelInNodeResource;     /* +0x124 */
typedef struct { uint32_t vtable, name; uint8_t unknown_0x08[0x10]; uint8_t flags; } NodeModel;             /* +0x18 */
typedef struct {
    uint32_t unknown_0x00, name;
    uint8_t  unknown_0x08[0x10];
    uint32_t model, state;       /* +0x18 */
    uint8_t  unknown_0x20[0x0C];
    uint32_t flags;              /* +0x2C */
    uint8_t  unknown_0x30[0xAC];
    uint32_t sun;                /* +0xDC  SunLight * */
    uint8_t  unknown_0xE0[0x10];
} OwnDrawnNode;
typedef struct { uint8_t unknown_0x00[0xF0]; uint32_t scene; } CameraWithScene;           /* +0xF0 */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t light_nodes[2]; } SceneLightNodes;  /* +0x24  the second: ground_light_node of draw.c */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t light; } SceneLightNode;            /* +0x18 */
_Static_assert(offsetof(ModelInNode, model) == 0x2C, "ModelInNode layout");
_Static_assert(offsetof(OwnDrawnNode, flags) == 0x2C, "OwnDrawnNode layout");
_Static_assert(offsetof(OwnDrawnNode, sun) == 0xDC, "OwnDrawnNode layout");
_Static_assert(sizeof(OwnDrawnNode) == 0xF0, "OwnDrawnNode size");

static uint32_t own_node_make(void)
{
    const uint32_t bytes = sizeof(OwnDrawnNode);
    const uint32_t node = guest_thiscall(RESOURCE_ALLOCATE_VA, 0, 1, &bytes);
    return node ? guest_thiscall(DRAWN_NODE_CONSTRUCT_VA, node, 0, NULL) : 0;
}

static void model_in_node_load(uint32_t self, uint32_t resource_va)
{
    ModelInNode *held = GUEST(ModelInNode, self);

    guest_thiscall(HOLDER_LOAD_VA, self, 1, &resource_va);
    const uint32_t resource = held->resource;
    held->model = shared_object_get(GUEST(const ModelInNodeResource, resource)->model);
    if (!held->model) {
        guest_thiscall(RESOURCE_ASK_TITLE_VA, resource, 0, NULL);
        return;
    }
    held->node = own_node_make();
    GUEST(OwnDrawnNode, held->node)->model = held->model;
    GUEST(OwnDrawnNode, held->node)->name = GUEST(const NodeModel, held->model)->name;
    const uint32_t state = guest_thiscall(GUEST(const NodeThingClass, GUEST_U32(held->model))->make_state, held->model, 0, NULL);
    GUEST(OwnDrawnNode, held->node)->state = state;
    const uint32_t which = GUEST(const NodeModel, held->model)->flags & NODE_MODEL_IS_GROUND ? 1u : 0u;
    const SceneLightNodes *scene = GUEST(const SceneLightNodes, GUEST(const CameraWithScene, GUEST_U32(GRAPHICS_CAMERA_VA))->scene);
    GUEST(OwnDrawnNode, held->node)->sun = GUEST(const SceneLightNode, scene->light_nodes[which])->light;
    guest_thiscall(DRAWN_NODE_PLACE_VA, held->node, 0, NULL);
    GUEST(OwnDrawnNode, held->node)->flags |= DRAWN_NODE_FLAG_0x20;
}

/* thiscall (resource); ret 4; two saved registers; no result is read */
void resources_glue_model_in_node_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    model_in_node_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}
