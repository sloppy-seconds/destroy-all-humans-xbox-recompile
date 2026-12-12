/*
 * The resource database: finding a named, typed resource in the loaded blocks,
 * and the damage table looked up through it.
 */
#include "types/resources.h"
#include "types/objects.h"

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

/* ---- glue ---- */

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
