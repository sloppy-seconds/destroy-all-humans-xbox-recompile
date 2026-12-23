/* The damage record: what a hit carries to the take-damage chain
 * (DAMAGE_RECORD_INIT_VA builds one, 0x0007E8B0 takes it). */
#ifndef DAH_TYPES_DAMAGE_H
#define DAH_TYPES_DAMAGE_H

#include <stdint.h>
#include <stddef.h>

typedef struct { float x, y, z; } DamageVec3;

typedef struct {
    float      amount;           /* +0x00 */
    uint32_t   source_va;        /* +0x04 who dealt it (0: none) */
    int32_t    kind;             /* +0x08 -1 for a plain health change */
    DamageVec3 vec_0x0C;         /* +0x0C these four start as the zero vector (0x278BEC) */
    DamageVec3 vec_0x18;         /* +0x18 */
    uint8_t    flag_0x24;        /* +0x24 starts 0 */
    uint8_t    flag_0x25;        /* +0x25 the init's last argument */
    uint8_t    pad_0x26[2];      /* not copied by damage_record_copy */
    DamageVec3 vec_0x28;         /* +0x28 */
    DamageVec3 vec_0x34;         /* +0x34 */
    uint8_t    flag_0x40;        /* +0x40 starts 0 */
    uint8_t    pad_0x41[3];      /* not copied */
    uint32_t   handle_0x44;      /* +0x44 from the init's handle argument (+8) */
    uint32_t   handle_0x48;      /* +0x48 (+0xC) */
    uint32_t   handle_va;        /* +0x4C the handle argument itself */
} DamageRecord;
_Static_assert(offsetof(DamageRecord, flag_0x25) == 0x25, "DamageRecord.flag_0x25");
_Static_assert(offsetof(DamageRecord, vec_0x28) == 0x28, "DamageRecord.vec_0x28");
_Static_assert(offsetof(DamageRecord, handle_va) == 0x4C, "DamageRecord.handle_va");
_Static_assert(sizeof(DamageRecord) == 0x50, "DamageRecord size");

#endif
