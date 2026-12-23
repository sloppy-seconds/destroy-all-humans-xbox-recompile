/* The wasm boot build's guest memory access (issue 052). tools/wasm_boot_build.sh
 * puts this in place of the one XBOX_PTR line of recomp_types.h, and
 * tools/wasm/memops.py rewrites every MEMn access of the lifted code into the
 * LD_* / ST_* below; nothing else in the lifted code changes.
 *
 * Guest VA == wasm address, with the RAM mirrors and the tiled aperture folded
 * (third_party/xboxrecomp/src/kernel/xbox_wasm.h). An access at or above
 * 0xFD000000 goes to xbox_wasm_mmio_read/write, which does what the native page
 * trap does for that address: a trapped register reaches its model with
 * (address, value, size), anything else is plain memory. Below 0xFD000000 it is
 * the plain access, as before. */
#include "xbox_wasm.h"
#define XBOX_PTR(addr) xbox_wasm_va((uint32_t)(addr))

#define XBOX_WASM_DEV(a) (__builtin_expect((uint32_t)(a) >= XBOX_WASM_DEVICES, 0))

static inline uint8_t xbox_ld8(uint32_t a)
{ return XBOX_WASM_DEV(a) ? (uint8_t)xbox_wasm_mmio_read(a, 1) : *(volatile uint8_t *)xbox_wasm_va(a); }
static inline uint16_t xbox_ld16(uint32_t a)
{ return XBOX_WASM_DEV(a) ? (uint16_t)xbox_wasm_mmio_read(a, 2) : *(volatile uint16_t *)xbox_wasm_va(a); }
static inline uint32_t xbox_ld32(uint32_t a)
{ return XBOX_WASM_DEV(a) ? (uint32_t)xbox_wasm_mmio_read(a, 4) : *(volatile uint32_t *)xbox_wasm_va(a); }
static inline uint64_t xbox_ld64(uint32_t a)
{ return XBOX_WASM_DEV(a) ? xbox_wasm_mmio_read(a, 8) : *(volatile uint64_t *)xbox_wasm_va(a); }
static inline float xbox_ldf(uint32_t a)
{
    if (XBOX_WASM_DEV(a)) { uint32_t b = (uint32_t)xbox_wasm_mmio_read(a, 4); float f; memcpy(&f, &b, 4); return f; }
    return *(volatile float *)xbox_wasm_va(a);
}
static inline double xbox_ldd(uint32_t a)
{
    if (XBOX_WASM_DEV(a)) { uint64_t b = xbox_wasm_mmio_read(a, 8); double d; memcpy(&d, &b, 8); return d; }
    return *(volatile double *)xbox_wasm_va(a);
}

static inline void xbox_st8(uint32_t a, uint8_t v)
{ if (XBOX_WASM_DEV(a)) xbox_wasm_mmio_write(a, v, 1); else *(volatile uint8_t *)xbox_wasm_va(a) = v; }
static inline void xbox_st16(uint32_t a, uint16_t v)
{ if (XBOX_WASM_DEV(a)) xbox_wasm_mmio_write(a, v, 2); else *(volatile uint16_t *)xbox_wasm_va(a) = v; }
static inline void xbox_st32(uint32_t a, uint32_t v)
{ if (XBOX_WASM_DEV(a)) xbox_wasm_mmio_write(a, v, 4); else *(volatile uint32_t *)xbox_wasm_va(a) = v; }
static inline void xbox_st64(uint32_t a, uint64_t v)
{ if (XBOX_WASM_DEV(a)) xbox_wasm_mmio_write(a, v, 8); else *(volatile uint64_t *)xbox_wasm_va(a) = v; }
static inline void xbox_stf(uint32_t a, float v)
{
    if (XBOX_WASM_DEV(a)) { uint32_t b; memcpy(&b, &v, 4); xbox_wasm_mmio_write(a, b, 4); }
    else *(volatile float *)xbox_wasm_va(a) = v;
}
static inline void xbox_std(uint32_t a, double v)
{
    if (XBOX_WASM_DEV(a)) { uint64_t b; memcpy(&b, &v, 8); xbox_wasm_mmio_write(a, b, 8); }
    else *(volatile double *)xbox_wasm_va(a) = v;
}

/* The value conversions are the assignment's: the parameter types are the
 * lvalue types of the MEMn macros. */
#define LD_MEM8(a)    xbox_ld8((uint32_t)(a))
#define LD_MEM16(a)   xbox_ld16((uint32_t)(a))
#define LD_MEM32(a)   xbox_ld32((uint32_t)(a))
#define LD_SMEM8(a)   ((int8_t)xbox_ld8((uint32_t)(a)))
#define LD_SMEM16(a)  ((int16_t)xbox_ld16((uint32_t)(a)))
#define LD_SMEM32(a)  ((int32_t)xbox_ld32((uint32_t)(a)))
#define LD_SMEM64(a)  ((int64_t)xbox_ld64((uint32_t)(a)))
#define LD_MEMF(a)    xbox_ldf((uint32_t)(a))
#define LD_MEMD(a)    xbox_ldd((uint32_t)(a))
#define ST_MEM8(a, v)   xbox_st8((uint32_t)(a), (uint8_t)(v))
#define ST_MEM16(a, v)  xbox_st16((uint32_t)(a), (uint16_t)(v))
#define ST_MEM32(a, v)  xbox_st32((uint32_t)(a), (uint32_t)(v))
#define ST_SMEM8(a, v)  xbox_st8((uint32_t)(a), (uint8_t)(int8_t)(v))
#define ST_SMEM16(a, v) xbox_st16((uint32_t)(a), (uint16_t)(int16_t)(v))
#define ST_SMEM32(a, v) xbox_st32((uint32_t)(a), (uint32_t)(int32_t)(v))
#define ST_SMEM64(a, v) xbox_st64((uint32_t)(a), (uint64_t)(int64_t)(v))
#define ST_MEMF(a, v)   xbox_stf((uint32_t)(a), (float)(v))
#define ST_MEMD(a, v)   xbox_std((uint32_t)(a), (double)(v))
