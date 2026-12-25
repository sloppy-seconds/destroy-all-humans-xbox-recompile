/*
 * The title's own memory and string routines (fastcall versions it uses
 * internally; the C runtime's are elsewhere and are not these).
 *
 * The copies run forward, four bytes at a time and then the remaining
 * bytes, exactly like `rep movsd` + `rep movsb`. For overlapping buffers that
 * is not memmove and not necessarily what libc's memcpy does, so the loops
 * here are written out rather than calling libc.
 */
#include "readable.h"

#include <string.h>

/* rep movsd + rep movsb: forward, dword by dword, then the tail bytes. Each
 * dword is read before it is written, as the hardware does. */
static void copy_forward(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t i;
    for (i = 0; i + 4 <= (n & ~3u); i += 4) {
        uint32_t w;
        memcpy(&w, GUEST(uint8_t, src + i), 4);
        memcpy(GUEST(uint8_t, dst + i), &w, 4);
    }
    for (; i < n; i++)
        *GUEST(uint8_t, dst + i) = *GUEST(uint8_t, src + i);
}

/* 0x000D51D0: fill n bytes at dst with one byte value; returns dst. */
static uint32_t mem_fill(uint32_t dst, uint8_t value, uint32_t n)
{
    memset(GUEST(uint8_t, dst), value, n);
    return dst;
}

/* 0x000D5200: copy n bytes; returns dst. */
static uint32_t mem_copy(uint32_t dst, uint32_t src, uint32_t n)
{
    copy_forward(dst, src, n);
    return dst;
}

/* 0x000D5220: length of a NUL-terminated string. */
static uint32_t str_length(uint32_t s)
{
    return (uint32_t)strlen(GUEST(const char, s));
}

/* 0x000D5280: copy a string including its terminator, byte by byte;
 * returns dst. */
static uint32_t str_copy(uint32_t dst, uint32_t src)
{
    uint32_t i = 0;
    uint8_t c;
    do {
        c = *GUEST(uint8_t, src + i);
        *GUEST(uint8_t, dst + i) = c;
        i++;
    } while (c);
    return dst;
}

/* 0x000D52C0: append src (with its terminator) to the string at dst, like
 * strcat; returns dst. (A first reading took the result for the end of the
 * old string -- the `lea edx,[edi+1]` sits before the scan loop, so edx keeps
 * dst; the shadow harness flagged every call.) */
static uint32_t str_append(uint32_t dst, uint32_t src)
{
    uint32_t len_src = str_length(src) + 1;          /* with the terminator */
    copy_forward(dst + str_length(dst), src, len_src);
    return dst;
}

void memstr_glue_fill(void)   { g_eax = mem_fill(g_ecx, (uint8_t)g_edx, guest_arg(0)); guest_return(4); }
void memstr_glue_copy(void)   { g_eax = mem_copy(g_ecx, g_edx, guest_arg(0)); guest_return(4); }
void memstr_glue_length(void) { g_eax = str_length(g_ecx); guest_return(0); }
void memstr_glue_str_copy(void)   { g_eax = str_copy(g_ecx, g_edx); guest_return(0); }
void memstr_glue_str_append(void) { g_eax = str_append(g_ecx, g_edx); guest_return(0); }

/* 0x000D6100: copy one 4x4 float matrix (64 bytes); returns dst. */
void memstr_glue_copy64(void) { g_eax = mem_copy(g_ecx, g_edx, 64); guest_return(0); }

/* ---- what each may write, from the entry registers ---- */
static int one_range(GuestRange *out, int max, uint32_t va, uint32_t len)
{
    if (max < 1 || !len) return 0;
    out[0].va = va; out[0].len = len;
    return 1;
}
int memstr_writes_fill_copy(GuestRange *out, int max) { return one_range(out, max, g_ecx, guest_arg(0)); }
int memstr_writes_copy64(GuestRange *out, int max)    { return one_range(out, max, g_ecx, 64); }
int memstr_writes_none(GuestRange *out, int max)      { (void)out; (void)max; return 0; }
int memstr_writes_str_copy(GuestRange *out, int max)  { return one_range(out, max, g_ecx, str_length(g_edx) + 1); }
int memstr_writes_str_append(GuestRange *out, int max)
{
    return one_range(out, max, g_ecx + str_length(g_ecx), str_length(g_edx) + 1);
}

/* 0x000D52A0: strncpy into a buffer of `size` bytes, then force the last
 * byte to NUL, so the result is always terminated (and possibly truncated).
 * strncpy pads the rest of the buffer with NULs, so all `size` bytes are
 * written. Returns dst (in the glue). (The original calls the C runtime's strncpy; its
 * effect is written out here.) size 0 would write dst[-1], as the original. */
static void str_copy_bounded(char *dst, const char *src, uint32_t size)
{
    uint32_t i = 0;
    for (; i < size; i++) {
        dst[i] = src[i];
        if (!src[i])
            break;
    }
    for (; i < size; i++)
        dst[i] = 0;
    dst[(int32_t)(size - 1)] = 0;       /* size 0: dst[-1] (kept) */
}

void memstr_glue_str_copy_bounded(void)
{
    uint32_t dst = g_ecx;
    str_copy_bounded(GUEST(char, dst), GUEST(const char, g_edx), guest_arg(0));
    g_eax = dst;
    guest_return(4);
}

/* 0x000D78B0: copy 48 bytes (a 3x4 matrix) from edx to ecx with mem_copy;
 * returns dst. */
void memstr_glue_copy48(void) { g_eax = mem_copy(g_ecx, g_edx, 0x30); guest_return(0); }
int memstr_writes_copy48(GuestRange *out, int max) { return one_range(out, max, g_ecx, 0x30); }

/* 0x0015D300: copy a 96-byte block (six 16-byte vectors: the original moves them one
 * aligned vector at a time, first to last); returns dst. */
#define VECTOR_BLOCK_BYTES 96u

static uint32_t copy_six_vectors(uint32_t dst, uint32_t src) { return mem_copy(dst, src, VECTOR_BLOCK_BYTES); }

/* thiscall, (source); ret 4; eax = this */
void memstr_glue_copy_six_vectors(void) { g_eax = copy_six_vectors(g_ecx, guest_arg(0)); guest_return(4); }
int memstr_writes_copy_six_vectors(GuestRange *out, int max) { return one_range(out, max, g_ecx, VECTOR_BLOCK_BYTES); }

/* A name kept in place, followed by its hash (0x000D54A0, seed 0). The name is cut to the
 * buffer and always terminated, so what is hashed is the stored name, not the source. */
#define NAME_HASH_VA 0x000D54A0u     /* fastcall: ecx = the string, edx = the seed */

typedef struct { char name[0x40]; uint32_t hash; } HashedName64;
typedef struct { char name[0x20]; uint32_t hash; } HashedName32;
_Static_assert(sizeof(HashedName64) == 0x44 && sizeof(HashedName32) == 0x24, "HashedName layout");

static uint32_t name_store_and_hash(uint32_t name_va, uint32_t source, uint32_t size)
{
    str_copy_bounded(GUEST(char, name_va), GUEST(const char, source), size);
    return guest_call(NAME_HASH_VA, name_va, 0, 0, NULL);
}

/* 0x00059E30: construct a hashed name of up to 63 characters. */
static void hashed_name64_set(uint32_t self, uint32_t source)
{
    GUEST(HashedName64, self)->hash = name_store_and_hash(self, source, sizeof(((HashedName64 *)0)->name));
}

/* thiscall, (string); ret 4; eax = this. One saved register sits below the entry esp when
 * the hash is called. */
void memstr_glue_hashed_name64_set(void)
{
    const uint32_t entry = g_esp, self = g_ecx, source = guest_arg(0);
    g_esp = entry - 4u;
    hashed_name64_set(self, source);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int memstr_writes_hashed_name64_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HashedName64));
}

/* 0x000DC680: give the object its hashed name (up to 31 characters), once: an object that
 * already has a name keeps it. */
typedef struct {
    uint8_t      unknown_0x000[0x4D8];
    HashedName32 label;          /* +0x4D8 */
} LabelledObject;
_Static_assert(offsetof(LabelledObject, label) == 0x4D8, "LabelledObject layout");

static void label_set_once(uint32_t self, uint32_t source)
{
    LabelledObject *o = GUEST(LabelledObject, self);
    if (o->label.name[0] != 0)
        return;
    o->label.hash = name_store_and_hash(self + (uint32_t)offsetof(LabelledObject, label), source,
                                        sizeof o->label.name);
}

/* thiscall, (string); ret 4; the only caller ignores eax (path-dependent residue). One saved
 * register sits below the entry esp when the hash is called. */
void memstr_glue_label_set_once(void)
{
    const uint32_t entry = g_esp, self = g_ecx, source = guest_arg(0);
    g_esp = entry - 4u;
    label_set_once(self, source);
    g_esp = entry;
    guest_return(4);
}

int memstr_writes_label_set_once(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(LabelledObject, label), sizeof(HashedName32));
}

/* 0x000D52F0: the first occurrence of the character `c` (the low byte of the
 * register, sign-extended before it is passed) in the NUL-terminated string,
 * as the C runtime's strchr (0x0013AFB0) finds it: the address of the match
 * (the terminator when c is 0), or 0. The runtime routine is cdecl and
 * reads only. */
#define CRT_STRCHR_VA 0x0013AFB0u

static uint32_t str_find_char(uint32_t s, int8_t c)
{
    uint32_t args[2];
    args[0] = s;
    args[1] = (uint32_t)(int32_t)c;
    return guest_call(CRT_STRCHR_VA, s, 0, 2, args);
}

void memstr_glue_str_find_char(void) { g_eax = str_find_char(g_ecx, (int8_t)g_edx); guest_return(0); }

/* 0x000D83A0: copy n bytes from src to dst (mem_copy); says yes. The call takes a
 * fourth argument that it ignores. */
static void copy_block(uint32_t dst, uint32_t src, uint32_t n) { mem_copy(dst, src, n); }

/* stdcall, (src, dst, n, unused); al = 1, the rest of eax is the copy's result (dst) */
void memstr_glue_copy_block(void)
{
    uint32_t src = guest_arg(0), dst = guest_arg(1);
    copy_block(dst, src, guest_arg(2));
    g_eax = (dst & ~0xFFu) | 1u;
    guest_return(16);
}

int memstr_writes_copy_block(GuestRange *out, int max) { return one_range(out, max, guest_arg(1), guest_arg(2)); }

/* 0x000D6B90: copy a placement: its 3x4 matrix (48 bytes, mem_copy), then the three
 * words that follow it (the matrix is copied first, as the original does). Returns dst. */
typedef struct {
    uint8_t  matrix[48];
    uint32_t tail[3];           /* +0x30 */
} Placement;
_Static_assert(offsetof(Placement, tail) == 0x30, "Placement layout");

static uint32_t placement_copy(uint32_t dst, uint32_t src)
{
    Placement *to = GUEST(Placement, dst);
    const Placement *from = GUEST(const Placement, src);
    mem_copy(dst, src, sizeof to->matrix);
    for (unsigned i = 0; i < 3; i++)
        to->tail[i] = from->tail[i];
    return dst;
}

/* thiscall, one argument (the source), pops 4; eax = the destination */
void memstr_glue_placement_copy(void)
{
    g_eax = placement_copy(g_ecx, guest_arg(0));
    guest_return(4);
}
int memstr_writes_placement_copy(GuestRange *out, int max) { return one_range(out, max, g_ecx, sizeof(Placement)); }

/* 0x000D5410: printf into a buffer of `size` bytes (the runtime's vsnprintf, 0x0013AE22),
 * then force the last byte to NUL so the text is always terminated. A size of 0 writes
 * dst[-1] (kept). Returns what vsnprintf returned. */
#define CRT_VSNPRINTF_VA 0x0013AE22u   /* cdecl (dst, size, format, pointer to the arguments) */

static uint32_t format_into(uint32_t dst, uint32_t size, uint32_t format, uint32_t varargs)
{
    const uint32_t args[4] = { dst, size, format, varargs };
    uint32_t written = guest_thiscall(CRT_VSNPRINTF_VA, format, 4, args);
    GUEST(char, dst)[(int32_t)(size - 1u)] = 0;
    return written;
}

/* cdecl (dst, size, format, ...): the caller pops; the variable arguments start after format */
void memstr_glue_format_into(void)
{
    g_eax = format_into(guest_arg(0), guest_arg(1), guest_arg(2), g_esp + 4u + 3u * sizeof(uint32_t));
    guest_return(0);
}

int memstr_writes_format_into(GuestRange *out, int max)
{
    uint32_t dst = guest_arg(0), size = guest_arg(1);
    return size ? add_write_range(out, max, 0, dst, size) : add_write_range(out, max, 0, dst - 1u, 1);
}

/* 0x000D5270: compare two strings ignoring case (the C runtime's stricmp): zero when
 * equal, otherwise the difference of the first differing lowercased characters. */
#define CRT_STRICMP_VA 0x0013A829u

static uint32_t str_compare_no_case(uint32_t a, uint32_t b)
{
    uint32_t args[2] = { a, b };
    return guest_thiscall(CRT_STRICMP_VA, a, 2, args);
}

/* fastcall-like: ecx = first string, edx = second; plain ret; eax = the difference */
void memstr_glue_str_compare_no_case(void)
{
    uint32_t a = g_ecx, b = g_edx;
    g_eax = str_compare_no_case(a, b);
    guest_return(0);
}

/* 0x000D83C0: a cdecl wrapper around the byte copy (0x000D5200): it takes
 * dst, src, n on the stack and forwards them, returning dst. */
void memstr_glue_copy_forward(void)
{
    g_eax = mem_copy(guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(16);
}

int memstr_writes_copy_forward(GuestRange *out, int max)
{
    /* the snapshot caps each range at 512 bytes anyway; declaring the whole
     * copy would trip the 96 KB pool bound on large copies and skip them */
    uint32_t n = guest_arg(2);
    return one_range(out, max, guest_arg(0), n < 512u ? n : 512u);
}

/* 0x000DA9A0: fastcall (src in ecx, dst in edx). If the source contains a
 * colon, bounded-copy the whole source into dst (0x104 bytes, always
 * terminated). Otherwise dst becomes the default string at 0x002339F4 with
 * the source appended. Returns dst either way; the append is a tail call. */
#define COLON_FIND_9A0_VA   0x000D52F0u
#define COLON_COPY_VA       0x000D52A0u
#define COLON_PREFIX_VA     0x000D5280u
#define COLON_APPEND_VA     0x000D52C0u
#define COLON_DEFAULT_VA    0x002339F4u
#define COLON_BUDGET        0x104u

static uint32_t copy_colon_or_prefixed(uint32_t dst, uint32_t src)
{
    const uint32_t probe = (dst & ~0xFFu) | 0x3Au;   /* SET_LO8 keeps the upper bits */
    if (guest_call(COLON_FIND_9A0_VA, src, probe, 0, NULL) != 0)
    {
        const uint32_t size_arg = COLON_BUDGET;
        guest_call(COLON_COPY_VA, dst, src, 1, &size_arg);
        return 0;                       /* done: the glue returns */
    }
    guest_call(COLON_PREFIX_VA, dst, COLON_DEFAULT_VA, 0, NULL);
    return 1;                           /* done: the glue tail-jumps the append */
}

void memstr_glue_copy_colon_or_prefixed(void)
{
    uint32_t src = g_ecx, dst = g_edx;
    if (copy_colon_or_prefixed(dst, src) == 0)
    {
        g_eax = dst;
        guest_return(0);
        return;
    }
    g_edx = src;
    guest_tail_jump(COLON_APPEND_VA, dst);
    g_eax = dst;                        /* strcat returns dst; the callee's ret pops 0 */
}

int memstr_writes_copy_colon_or_prefixed(GuestRange *out, int max)
{
    uint32_t prefixed = str_length(COLON_DEFAULT_VA) + str_length(g_ecx) + 1u;
    uint32_t len = prefixed > COLON_BUDGET ? prefixed : COLON_BUDGET;
    return one_range(out, max, g_edx, len);   /* one range covers both branches */
}

/* 0x000D5410 formats into a caller-supplied buffer; it is called lifted. */
#define DEBUG_FORMAT_INTO_VA     0x000D5410u
#define DEBUG_FORMAT_STRING_VA   0x0022EB78u
#define DEBUG_WIDE_BUFFER_VA     0x00265A50u
#define DEBUG_FORMAT_SIZE        0x80u

/* 0x00089A70: format the value arg+1 through the fixed format string into a
 * frame buffer, then copy it into the global wide buffer one byte at a time,
 * each byte sign-extended to 16 bits (kept), stopping after the terminator's
 * wide zero. Returns the global wide buffer. */
static uint32_t debug_format_wide(uint32_t value, uint32_t buffer)
{
    const uint32_t shown = value + 1u;
    const uint32_t args[4] = { buffer, DEBUG_FORMAT_SIZE,
                               DEBUG_FORMAT_STRING_VA, shown };
    guest_call_raw(DEBUG_FORMAT_INTO_VA, buffer, 0u, 4u, args);
    {
        uint32_t src = buffer, dst = DEBUG_WIDE_BUFFER_VA;
        for (;;) {
            const uint8_t ch = *GUEST(const uint8_t, src);
            *GUEST(uint16_t, dst) = (uint16_t)(int16_t)(int8_t)ch;
            src = src + 1u;
            dst = dst + 2u;
            if (ch == 0u)
                break;
        }
    }
    return DEBUG_WIDE_BUFFER_VA;
}

/* thiscall, one argument; ret 4. The frame buffer sits just below the entry
 * slot and the format call's own frame below that. */
void memstr_glue_debug_format_wide(void)
{
    const uint32_t entry = g_esp;
    const uint32_t value = guest_arg(0);
    const uint32_t buffer = entry - DEBUG_FORMAT_SIZE;
    g_esp = buffer - 0x10u;
    g_eax = debug_format_wide(value, buffer);
    g_esp = entry;
    guest_return(4);
}

int memstr_writes_debug_format_wide(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, DEBUG_WIDE_BUFFER_VA,
                           DEBUG_FORMAT_SIZE * 2u);
}

/* 0x000DC0F0: build the path of a package file, "<directory>\<name>.pkg", in a buffer of
 * 0x104 bytes: the whole directory buffer is copied, then each part is appended, cut off
 * at the end of the buffer. The separator and the extension are read from the image. */
#define PATH_MAX_BYTES     0x104u
#define PATH_SEPARATOR_VA  0x00233BD8u      /* a backslash */
#define PACKAGE_SUFFIX_VA  0x00233BD0u      /* ".pkg" */

typedef struct {
    uint8_t unknown_0x00[0x244];
    char    directory[PATH_MAX_BYTES];      /* +0x244 */
} PackageDirectory;
_Static_assert(offsetof(PackageDirectory, directory) == 0x244, "PackageDirectory layout");

/* Append `part` to the path; `room` gets the space there was for it. Returns where the
 * part starts. */
static uint32_t path_append(uint32_t path_va, uint32_t part_va, uint32_t *room)
{
    uint32_t length = str_length(path_va);
    uint32_t space = PATH_MAX_BYTES - length;
    *room = space;
    str_copy_bounded(GUEST(char, path_va + length), GUEST(const char, part_va), space);
    return path_va + length;
}

/* Returns where the extension starts; `last_room` gets the space there was for it. */
static uint32_t package_path_build(const PackageDirectory *from, uint32_t path_va, uint32_t name_va,
                                   uint32_t *last_room)
{
    uint32_t room;
    memcpy(GUEST(char, path_va), from->directory, sizeof from->directory);
    path_append(path_va, PATH_SEPARATOR_VA, &room);
    path_append(path_va, name_va, &room);
    return path_append(path_va, PACKAGE_SUFFIX_VA, last_room);
}

/* The object in eax, the path buffer in ebx, (name); ret 4; eax = where the last part went.
 * The last copy is a tail jump, so its size stays in the name's argument slot. */
void memstr_glue_package_path_build(void)
{
    g_eax = package_path_build(GUEST(const PackageDirectory, g_eax), g_ebx, guest_arg(0),
                               GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

/* the buffer, and the argument slot */
int memstr_writes_package_path_build(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ebx, PATH_MAX_BYTES);
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000DB3C0: the folder of the sound blocks for the language in use, "blocks\audio\<letter>", the
 * letter being the first of the language's name. */
#define LANGUAGE_NUMBER_VA   0x000D9BE0u     /* () */
#define LANGUAGE_NAME_VA     0x000D9C00u     /* (number in ecx) */
#define FORMAT_INTO_VA       0x000D5410u     /* cdecl (dst, size, format, ...) */
#define AUDIO_FOLDER_FORMAT_VA 0x00233B8Cu   /* "blocks\\audio\\%c" */
enum { AUDIO_FOLDER_BYTES = 0x104 };

static uint32_t audio_folder_name(uint32_t dst)
{
    const uint32_t name = guest_thiscall(LANGUAGE_NAME_VA, guest_call(LANGUAGE_NUMBER_VA, 0, 0, 0, NULL), 0, NULL);
    const int32_t letter = *GUEST(const int8_t, name);
    const uint32_t arguments[4] = { dst, AUDIO_FOLDER_BYTES, AUDIO_FOLDER_FORMAT_VA, (uint32_t)letter };
    return guest_thiscall(FORMAT_INTO_VA, dst, 4, arguments);
}

/* one argument (the path out); ret 4; slot +0x68 of the title object's vtables 0x0022B510 and 0x00233B18;
 * the result is the printing's */
void memstr_glue_audio_folder_name(void)
{
    g_eax = audio_folder_name(guest_arg(0));
    guest_return(4);
}

int memstr_writes_audio_folder_name(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), AUDIO_FOLDER_BYTES);
}

/* 0x000D53D0: the next word of a string: the C runtime's strtok. string is 0 to go on in the last one. */
#define CRT_STRTOK_VA 0x0013B9A6u            /* cdecl (string, delimiters) */

static uint32_t string_next_word(uint32_t string, uint32_t delimiters)
{
    const uint32_t arguments[2] = { string, delimiters };
    return guest_call(CRT_STRTOK_VA, 0, 0, 2, arguments);
}

/* registers: string, delimiters; plain ret; eax = the word, or 0. The runtime ends the word with a 0 in the
 * string and keeps its place in the thread's data: small_writes_decline. */
void memstr_glue_string_next_word(void)
{
    g_eax = string_next_word(g_ecx, g_edx);
    guest_return(0);
}
