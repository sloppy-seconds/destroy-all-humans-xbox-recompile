/*
 * 0x000D54A0 -- the title's string hash: CRC-32/MPEG-2 of the lowercased string.
 *
 * Asset and object names are looked up by this hash. It is the plain table-driven
 * MSB-first CRC with polynomial 0x04C11DB7, initial value and final XOR 0xFFFFFFFF
 * (scripts/old_builds/ufo_crc.py reproduces it and matches 6,419 known names).
 *
 * Convention: __fastcall. ecx = the NUL-terminated string, edx = a seed that is
 * complemented on entry (0 gives the standard CRC); the result is in eax.
 *
 * Both tables are the title's own data, used in place:
 *   0x002504A8  256 x u32  CRC table (entry 1 = 0x04C11DB7)
 *   0x002508A8  256 x u8   lowercase map ('A'..'Z' -> 'a'..'z')
 *
 * A quirk kept on purpose: the character indexes the lowercase map *sign-
 * extended* (movsx), so bytes 0x80..0xFF read the 128 bytes just before the map.
 * Those are the last 32 entries of the CRC table, which sits directly in front of
 * it. Names are ASCII in practice, but a faithful version must hash the same
 * bytes the same way, so this one indexes the same memory.
 *
 * Evidence: src/recomp/gen/recomp_0020.c, sub_000D54A0.
 */
#include "readable.h"

#define CRC_TABLE_VA   0x002504A8u
#define LOWERCASE_VA   0x002508A8u

static uint32_t string_crc(const char *s, uint32_t seed)
{
    const uint32_t *crc_table = GUEST(const uint32_t, CRC_TABLE_VA);
    const uint8_t *lowercase = GUEST(const uint8_t, LOWERCASE_VA);
    uint32_t crc = ~seed;

    for (; *s; s++) {
        uint8_t c = lowercase[(int8_t)*s];          /* signed index: see above */
        crc = (crc << 8) ^ crc_table[c ^ (crc >> 24)];
    }
    return ~crc;
}

void strcrc_glue(void)
{
    g_eax = string_crc(GUEST(const char, g_ecx), g_edx);
    guest_return(0);
}

/* Reads only. */
int strcrc_writes(GuestRange *out, int max)
{
    (void)out; (void)max;
    return 0;
}

/* Return 0 for the current token, or a one-based table slot; -1 means no match.
 * A null current-token pointer also returns -1. The table is null-terminated. */
#define LUA_TOKEN_CURRENT_VA 0x0023F488u
#define LUA_TOKEN_TABLE_VA   0x0023F48Cu

static int lua_string_equal(const char *a, const char *b)
{
    while (*a == *b) {
        if (*a == '\0')
            return 1;
        a++;
        b++;
    }
    return 0;
}

static int32_t lua_token_index(uint32_t name_va)
{
    const char *name = GUEST(const char, name_va);
    const char *current = GUEST(const char, GUEST_U32(LUA_TOKEN_CURRENT_VA));
    const uint32_t *table = GUEST(const uint32_t, LUA_TOKEN_TABLE_VA);

    if (!current)
        return -1;
    if (lua_string_equal(current, name))
        return 0;
    for (uint32_t index = 0; table[index]; index++)
        if (lua_string_equal(GUEST(const char, table[index]), name))
            return (int32_t)(index + 1);
    return -1;
}

void strcrc_glue_lua_token_index(void)
{
    g_eax = (uint32_t)lua_token_index(guest_arg(0));
    guest_return(4);
}

int strcrc_writes_lua_token_index(GuestRange *out, int max)
{
    (void)out; (void)max;
    return 0;
}
