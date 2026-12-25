/*
 * The resource database: named, typed data (tables, models, scripts) living in
 * the loaded blocks, found by a (type, name) pair of string CRCs. Shared by the
 * routines in resources.c. Partial layouts: unknown_0xNN is padding; every
 * named field has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_RESOURCES_H
#define DAH_READABLE_TYPES_RESOURCES_H

#include "../readable.h"
#include <stdbool.h>
#include <stddef.h>

/* An open-addressing table (containers.c, 0x0019E6E0). The marker returned when
 * a key is absent: */
#define PROBE_NOT_FOUND 0xA00FA00Fu
uint32_t probe_table_find(uint32_t table_va, uint32_t key);

/* One resource: which loaded block holds it, and where in that block. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t block;              /* +0x0C  block id */
    uint32_t offset;             /* +0x10  from the block's base */
    uint8_t  unknown_0x14[0x04];
} ResourceEntry;
_Static_assert(sizeof(ResourceEntry) == 0x18, "ResourceEntry size");
_Static_assert(offsetof(ResourceEntry, block) == 0x0C, "ResourceEntry.block");
_Static_assert(offsetof(ResourceEntry, offset) == 0x10, "ResourceEntry.offset");

/* A block as loaded into memory. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t base_va;            /* +0x18 */
    uint8_t  unknown_0x1C[0x0C];
} ResourceBlock;
_Static_assert(sizeof(ResourceBlock) == 0x28, "ResourceBlock size");
_Static_assert(offsetof(ResourceBlock, base_va) == 0x18, "ResourceBlock.base_va");

/* The index of one resource set: the blocks, the entries, and a probe table
 * from (type ^ name) to an entry number. */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t blocks_va;          /* +0x08  ResourceBlock[] */
    uint32_t entries_va;         /* +0x0C  ResourceEntry[] */
    uint8_t  unknown_0x10[0x08];
    uint32_t lookup_va;          /* +0x18  ProbeTable: key -> entry number */
} ResourceIndex;
_Static_assert(offsetof(ResourceIndex, blocks_va) == 0x08, "ResourceIndex.blocks_va");
_Static_assert(offsetof(ResourceIndex, entries_va) == 0x0C, "ResourceIndex.entries_va");
_Static_assert(offsetof(ResourceIndex, lookup_va) == 0x18, "ResourceIndex.lookup_va");

typedef struct {
    uint8_t  unknown_0x000[0x240];
    uint32_t index_va;           /* +0x240 ResourceIndex * */
} ResourceSet;
_Static_assert(offsetof(ResourceSet, index_va) == 0x240, "ResourceSet.index_va");

/* A database: its resource sets (one current), and the ids of the (up to four)
 * blocks loaded now, -1 terminated. */
#define RESOURCE_LOADED_BLOCKS 4
typedef struct {
    uint8_t  unknown_0x000[0x4B4];
    uint32_t cache_va;           /* +0x4B4 ResourceCache * (resources.c) */
    uint8_t  unknown_0x4B8[0xB9C - 0x4B8];
    uint32_t sets_va[2];         /* +0xB9C ResourceSet * */
    uint32_t current_set;        /* +0xBA4 */
    uint8_t  unknown_0xBA8[0x40];
    uint32_t loaded_blocks[RESOURCE_LOADED_BLOCKS];   /* +0xBE8 */
} ResourceDatabase;
_Static_assert(offsetof(ResourceDatabase, cache_va) == 0x4B4, "ResourceDatabase.cache_va");
_Static_assert(offsetof(ResourceDatabase, sets_va) == 0xB9C, "ResourceDatabase.sets_va");
_Static_assert(offsetof(ResourceDatabase, current_set) == 0xBA4, "ResourceDatabase.current_set");
_Static_assert(offsetof(ResourceDatabase, loaded_blocks) == 0xBE8, "ResourceDatabase.loaded_blocks");

/* arrays.c, 0x000DB950: is `block` one of a database's loaded blocks. */
typedef struct { uint8_t unknown_0x000[0xBE8]; uint32_t list[4]; } List4BE8;
bool in_list4_be8(const List4BE8 *o, uint32_t key, uint32_t *last);

/* The manager in front of the databases: a shared one inside it, the current
 * level's by pointer. */
#define RESOURCE_MANAGER_SHARED_TYPES 0x20u   /* flags: three types come from the shared database */
typedef struct {
    uint32_t vtable;             /* +0x0000 ResourceManagerVtable * */
    uint8_t  unknown_0x0004[0x2618];
    ResourceDatabase shared;     /* +0x261C */
    uint8_t  unknown_after_shared[0x4A28 - 0x261C - sizeof(ResourceDatabase)];
    uint32_t level_va;           /* +0x4A28 ResourceDatabase * */
    uint8_t  unknown_0x4A2C[0x04];
    uint32_t flags;              /* +0x4A30 */
} ResourceManager;
_Static_assert(offsetof(ResourceManager, shared) == 0x261C, "ResourceManager.shared");
_Static_assert(offsetof(ResourceManager, level_va) == 0x4A28, "ResourceManager.level_va");
_Static_assert(offsetof(ResourceManager, flags) == 0x4A30, "ResourceManager.flags");

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t find;               /* +0x10 (type, name) -> resource address, 0x000DB500 */
} ResourceManagerVtable;
_Static_assert(offsetof(ResourceManagerVtable, find) == 0x10, "ResourceManagerVtable.find");

/* What a loaded thing (a mesh, a texture) keeps to find its data: 0x0019FDD0 is told it is in
 * use each time it is drawn. */
typedef struct {
    uint32_t type;               /* +0x00  a CRC, as in resource_find */
    uint8_t  unknown_0x04[4];
    uint32_t block;              /* +0x08  number in ResourceIndex.blocks_va */
    uint32_t offset;             /* +0x0C  from the block's base */
    uint8_t  unknown_0x10[4];
    uint32_t waiter;             /* +0x14  told when the block's data is there, or 0 */
} ResourceHandle;
_Static_assert(offsetof(ResourceHandle, block) == 0x08, "ResourceHandle layout");
_Static_assert(offsetof(ResourceHandle, waiter) == 0x14, "ResourceHandle layout");

/* The object at 0x00250B6C points to; the manager hangs off it. */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t manager_va;         /* +0x24 ResourceManager * */
} ResourceManagerHolder;
_Static_assert(offsetof(ResourceManagerHolder, manager_va) == 0x24, "ResourceManagerHolder.manager_va");

#endif
