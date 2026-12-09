# Assets: the group directory, textures and geometry

How a group's `.dir` indexes its packages, and the formats of textures and geometry
inside them. Layouts only: no game data is reproduced here, and the tools print
counts. The decoder is `web/assets` (TypeScript, runs in node and the browser); the
checks are `web/assets/tools/inspect.ts` (the whole disc) and `tools/verify-gpu.ts`
(against what the recompiled game gives the GPU). The package compression itself is
in `pkg.md`.

Status (2026-12-09): directory, blocks, textures and the two kinds of geometry
buffer are decoded and checked. What places meshes in the world and which material
each mesh's draw groups use are **not yet known** (see the end).

## `<group>.dir`

| offset | type | meaning |
|---|---|---|
| 0 | u32 | `0x48BBC7FA`: magic |
| 4 | u32 | `2`: version |
| 8 | u32 | packages |
| 12 | u32 | blocks |
| 16 | u32 | entries |
| 20 | u32 | 0 |
| 24 | u32[9] | section offsets |

Section 0 is the package names: a u32 count, then `char[260]` names. The order varies
by group (`farm` is `discard, stream, resident`), so a block names its package by
index. `pkg.md`'s earlier reading of the header as `1 + A + B` offsets was wrong:
those are 9 section offsets, then the sections.

**Section 1, blocks** (u32 count, then 40 bytes each). A block is one piece of a
package, packed or stored:

| word | meaning |
|---|---|
| 0 | packed size `<< 3`, package index in the low 3 bits |
| 1 | offset in the package file |
| 2 | unpacked size; equal to the packed size when the block is stored unpacked (the loader's own test, `0x0DC160`) |
| 3 | where the block's entry list starts in section 7 |
| 4 | not yet read (high half `0xFFC0` everywhere) |
| 5-9 | 0, 0, then a constant pair, then 0 |

**Section 2, entries** (u32 count, then 24 bytes each): type CRC, name CRC, block,
offset in the unpacked block, size, flags (0 everywhere seen). Type and name are
`string_crc` (`src/readable/strcrc.c`; standard CRC-32 over the ASCII-lowercased
name, seed 0, inverted). A record never needs a pointer to another: it names it by
CRC (a mesh names its geometry buffer, a texture slot its texture data).

**Section 7**: per block, a u32 count and the indices of the entries stored in it.
Sections 3-6 and 8: not yet read.

**Checked**: every block of every group on the disc unpacks to its stated size,
9,764 blocks in 12 groups.

A level has one large packed block of records (the resident block, about 10 MB in
the farm) and several hundred small ones, mostly stored, each holding one texture's
pixels, one geometry buffer or one animation, so that they can be streamed.

## Record types

Matched by CRC against strings in the executable or names tried (`web/assets/src/types.ts`):
`texturedata`, `material`, `mesh`, `meshdata`, `Lod`, `skin`, `terrain`, `instances`,
`animation`, `animationprogram`, `particle`, `font`, `regions`, `type`, `Lua`,
`stimulus`, `world`, `thoughts`. Two that matter here have no name yet:
`0x5B99558D` (a geometry buffer) and `0x5EE233E1` (a terrain patch's geometry).

The engine registers a factory per type (`0x0E1300`: `mesh` `0x0E00B0`, `terrain`
`0x0E1240`, `skin` `0x0E1290`, `material` `0x0E01B0`, eight more not yet named).

## Textures

A texture is two records:

- **the slot**, 44 bytes, in the space after the record that owns it: straight after
  a material in most cases, after other data following a mesh in some;
- **the texture data** (`texturedata`), the pixels of every mip level, exactly as
  the GPU reads them.

| slot word | meaning |
|---|---|
| 0 | format: index into the executable's table of NV2A formats |
| 1 | mip levels |
| 2, 3 | width, height |
| 4, 5 | not yet read |
| 6 | the texturedata's name |
| 7 | 0 |
| 8 | not yet read |
| 9 | `-1.0f` |
| 10 | size in bytes |

The format table, 16 NV2A colour formats: `06 04 02 05 12 1D 10 11 0C 0F 00 1A 13 20 28 27`
(`A8R8G8B8`, `A4R4G4B4`, `A1R5G5B5`, `R5G6B5`, their linear forms, `DXT1`, `DXT4/5`,
`Y8`, `A8Y8`, `LIN_Y8`, three more). The disc uses five of them: `DXT1` (3,124
textures), `DXT5` (1,402), swizzled `A8R8G8B8` (150), linear `A8R8G8B8` (107), linear
`A4R4G4B4` (29). Swizzled and DXT textures are powers of two; linear ones need not be
(a 128x480 font page).

Swizzling is the NV2A's (xemu `pgraph/swizzle.c`): the bits of x and y interleaved,
x first, while both dimensions have bits left. Each mip level is swizzled on its own.

**Checked**:
- **every texture on the disc**: 4,812, each with exactly one slot, all decoded. 4,806
  are exactly their mip chain's size; the other 6 are not yet looked at.
- **against the game**: on the farm route, 240 s, 0 `Warning:` lines, the game made
  529 texture uploads. 526 are disc textures, and all 526 have the same bytes, NV2A
  format, width and height as the disc's slot and data. The other 3 are not disc
  textures: two 640x448 render targets, whose first bytes happen to equal one, and a
  1x256 generated table.

## Geometry

A geometry buffer (`0x5B99558D`, 32-byte header) or a terrain patch's (`0x5EE233E1`,
24-byte header):

- geometry buffer, u32 words: 0, 0, 0, vertices, indices, stride | flags << 16 (flags
  0 or 3), draw groups, 0;
- terrain patch: 0, 0, vertices, indices, draw groups, 0; the stride is 24.

Then the 16-bit indices, at the next 128-byte boundary in the block, and the
vertices at the next 128-byte boundary after them. The indices are one triangle
strip, runs joined by degenerate triangles.

| layout | bytes | vertex program input |
|---|---|---|
| stride 28 (5,112 buffers) | position, 3 f32 | 0 |
| | uv, 2 f32 | 2 |
| | normal, 3 s16 normalised by 32767 | 1 |
| | 2 bytes not yet read | |
| terrain, stride 24 | position, 3 f32, in world space | 0 |
| | uv, 2 f32 | 1 |
| | colour, ARGB8 | 2 |
| stride 20 (39 buffers) | not yet checked | |

The colour input of model draws (input 3) is a per-draw constant, not vertex data.

**Checked**:
- **every buffer on the disc**: 5,151 fit their block, with every index below the
  vertex count.
- **against the game** (`DAH_GPU_INPUT_LOG`, the same 240 s run): every vertex
  program that draws disc geometry found a disc vertex at the same position in each
  of its batches (terrain 267 of 267, the three model programs 109, 79 and 13 of 13).
  Of those vertices:
  - terrain: 1,068 of 1,068 with the same uv and colour;
  - models: 701 of 703 with the same uv and normal. The 2 misses sit at a position two
    disc vertices share, with uv (0, 0) where both disc vertices have (0.5, 0.5).

  Positions that more than 16 disc vertices share (the origin) are not compared.
  Draws from other programs are not disc geometry: 2D screen-space UI, geometry
  made every frame, and skinned characters (`skin` records, not yet decoded).

## Not yet known

- **Placement.** The `mesh`, `terrain`, `Lod` and `instances` records begin alike:
  type, name, a 3x4 matrix with a box and a sphere (bounds), then a second 3x4 matrix.
  In `instances` the second matrix has rotations, so it is a placement transform.
  What links an instance to its mesh is not found yet.
- **Materials.** No record names a material, and the materials that follow a mesh
  in its block are not always the ones its draws use (checked against the game's
  draws). The link is made by the mesh's loader (`0x0E00B0`) at load time.
- **Terrain textures.** Terrain is drawn in several passes per patch, each with its
  own texture on stage 0; the terrain record does not name them.
- **`skin`**, the stride-20 layout, slot words 4, 5 and 8, the 6 oddly sized textures.
