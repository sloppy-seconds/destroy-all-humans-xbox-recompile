/* The wasm build's guest address translation (issue 047, docs/physics-step-plan.md
 * § "wasm"). tools/wasm_build.sh puts this in place of the one XBOX_PTR line of
 * recomp_types.h; nothing else in the lifted code changes.
 *
 * The native runtime (xbox_memory_layout.c, and the startup lines of every run) has
 * two 64 MB stores, not one:
 *   RAM:        the base view at 0 and 28 mirrors of it above (0 to 0x74000000);
 *   contiguous: the window at 0x80000000 (MmAllocateContiguousMemory's pool), with
 *               its own storage -- it does NOT alias RAM here, because the image is
 *               loaded at its own VA in RAM (the comment at the tiled aperture) --
 *               and the tiled aperture at 0xF0000000, a second view of it;
 * then three zeroed apertures with no register semantics: NV2A 16 MB at 0xFD000000,
 * MCPX 8 MB at 0xFE800000, flash 1 MB at 0xFF000000. The capture script checks both
 * aliasings in the live process. Here: RAM at offset 0, contiguous at 0x04000000,
 * the apertures from 0x08000000. An address the native layout leaves unmapped
 * faults there; here it calls xbox_fold_fault, which does not return.
 * RECOMP_EXT_VMA (extra guest VA above the mirrors) is not modelled: our runs do
 * not set it. */
uint32_t xbox_fold_fault(uint32_t va);
#define XBOX_FOLD_RAM     0x04000000u
#define XBOX_FOLD_SIZE    0x0A100000u
static inline uint32_t xbox_fold_va(uint32_t a)
{
    if (a < 0x74000000u)
        return a & 0x03FFFFFFu;
    if (a - 0x80000000u < 0x04000000u || a - 0xF0000000u < 0x04000000u)
        return 0x04000000u | (a & 0x03FFFFFFu);
    if (a - 0xFD000000u < 0x01000000u || a - 0xFE800000u < 0x00900000u)
        return a - 0xF5000000u;                /* 0xFD000000 -> 0x08000000 */
    return xbox_fold_fault(a);
}
#define XBOX_PTR(addr) ((uintptr_t)xbox_fold_va((uint32_t)(addr)) + g_xbox_mem_offset)
