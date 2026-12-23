# Assets: the group directory, textures and geometry

How a group's `.dir` indexes its packages, and the formats of textures and geometry
inside them. Layouts only: no game data is reproduced here, and the tools print
counts. The decoder is `web/assets` (TypeScript, runs in node and the browser); the
checks are `web/assets/tools/inspect.ts` (the whole disc) and `tools/verify-gpu.ts`
(against what the recompiled game gives the GPU). The package compression itself is
in `pkg.md`.

Status (2026-12-10): directory, blocks, textures, the two kinds of geometry buffer and
their draw groups, the pointer relocations, the static level's placement, material
lists and textures, and `instances` are decoded and checked against the game. Where
game objects (buildings, trees, fences, actors) are placed is not known yet. Details
under "Scene graph", gaps under "Not yet known".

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

## Fonts

A `font` record (`web/assets/src/font.ts`) is a glyph table and the materials of its
pages. The HUD's `SetFont` names it by the CRC of the name, in the level's own group.

| offset | meaning |
|---|---|
| +0 | pointer to the page list at the record's end: one material pointer per page |
| +4 | pages (2 or 3 in the fonts seen) |
| +8 | not yet read |
| +12 | u16 line height (the high half has held the same value in every font) |
| +16 | `0x1FF`, the table's mask |
| +20 | 512 slots of 16 bytes |

A glyph sits in slot `code & 0x1FF`; the slot's first word is its code (0: empty; the
empty slots hold leftover pointer-shaped words). The other three words: x0, y0 (u16
each), x1, y1, then advance (u8), an unread byte, the glyph's top below the line's
top (u8), and the page index (u8). Codes run from `0x20` to the private-use
`0xE000`-`0xE00E`, the button icons, on page 1.

**Checked**: the two fonts in every group that has them (12 groups): 239 or 240 glyphs
each, every glyph in its slot, every glyph's box inside its page's texture. A page is
a linear texture 128 texels wide (128x480, 128x368, ...). Not yet compared against
the game's text draws.

## String table

The text the GUI shows for a `#key` (`web/assets/src/strings.ts`): one record of type
`0xD2BB2C13` in the language group (`startup/e`), loaded by `0x0F81E0`, read by
`0x0F84A0` / `0x0F8250`.

- `+0` the mask (`0x1FFF`), then `mask + 1` slots of 8 bytes: the key's CRC (0 empty)
  and a pointer to the value. Lookup `0x19E6E0`: slot `crc & mask`, then linear
  probing. The key is the text after `#`.
- A value is 2 bytes, then the encoded text. Bits are read low bit first: a 16-bit
  decoded length, then tokens until it is reached: `0` and 5 bits (+1) of 8-bit
  literal bytes, or `1`, 5 bits (+4) and a 15-bit position: bytes copied from the
  dictionary, the value under the key `0xBC1CE7A7` (from its `+2`). When that value's
  bytes `+3` or `+5` are not 0, each decoded byte is one character; otherwise the
  bytes are UTF-16.

**Checked** (counts only): 3,437 strings decode to their header's length; 99.8% of the
characters are printable ASCII, 2 are control characters, and every character has a
glyph in the farm's font. The farm's scripts use 33 keys; all 33 are in the table.

## Geometry

A geometry buffer (`0x5B99558D`, 32-byte header) or a terrain patch's (`0x5EE233E1`,
24-byte header):

- geometry buffer, u32 words: 0, 0, 0, vertices, indices, stride | flags << 16 (flags
  0 or 3), draw groups, 0;
- terrain patch: 0, 0, vertices, indices, draw groups, 0; the stride is 24.

Then the 16-bit indices, at the next 128-byte boundary in the block, and the
vertices at the next 128-byte boundary after them. The indices are triangle strips,
runs joined by degenerate triangles. **Draw groups** follow the vertices: 12 bytes
each, six u16: vertex start, vertex count, index start, index count, material index,
primitive count. Each group is one draw, with absolute indices; the draw code
(`0x0E6E20`) reads the material index at `+8` and looks it up in the material list
the drawing node supplies. The group count is a 16-bit value (the draw code reads
`+0x18` as a short; the high half holds something else). Read this way for 4,973 of
6,411 buffers on the disc; for the rest the items are not where expected (zeros, mostly
in separately streamed blocks), and the whole strip is drawn as one.

| layout | bytes | vertex program input |
|---|---|---|
| stride 28 (5,112 buffers) | position, 3 f32 | 0 |
| | uv, 2 f32 | 2 |
| | normal, 3 s16 normalised by 32767 | 1 |
| | 2 bytes not yet read | |
| terrain, stride 24 | position, 3 f32, local to the piece | 0 |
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

## Scene graph

Ground truth here comes from `DAH_SCENE_TRACE=<file>` (`src/dah_scene_trace.c`, off
by default): it logs what the game's draw methods are given, for the mesh section draw
(`0x0E6E20`: the node, its material list, each group's material and texture stages),
the `Lod` draw (`0x0F6F70`) and the mesh draw (`0x0EFF80`), with their render state.
Every check below is the farm route, 200 s, 0 `Warning:` lines.

- **Records stay in place**, and every pointer field in them is **zero on disc**. A
  block is loaded as it is; when the group is entered, `0x19EC10` / `0x19EAE0` write
  each pointer from the block's **relocation table** (next section). Found with a
  hardware watchpoint on one material's `+0x6C` (gdb, `docs/HANDOFF.md` recipe): the
  loaded record differs from its disc bytes only in its pointer fields (698
  materials compared: only words 27-28, the texture stages, differ).
- **A record's own name** is its second word. For `Lod`, `terrain` and most other
  types it is the directory name; for `mesh` and `material` it often is not (a
  material's is an id shared by its copies: 760 ids over 1,448 farm materials).
- **Loaders.** `0x0E1300` and `0x0E9800` register a factory per record class, keyed
  by the CRC in the record's first word. Vtable slot 1 is the load method: mesh
  `0x0E6C90`, `0x2C84BEFF` `0x0F71D0`, `meshdata` `0x0E6990`; slot 4 the draw: mesh
  `0x0EFF80`, `Lod` `0x0F6F70`. Material: `0x0E5AA0` and `0x0E60A0`.

### Relocations

`web/assets/src/reloc.ts`. Where a block's table is: the low half of its descriptor's
word 4, signed: `-2` or `0`, none; another negative `-n`, the block's last `n` bytes;
otherwise the index of a block that is the table.

| offset | |
|---|---|
| +0 | `0x73934FB2` |
| +4 | inner count |
| +8 | outer count |
| +12 | five words, not read |
| +32 | inner entries, 8 bytes: field offset, target offset (same block) |
| then | outer entries, 12 bytes: field offset, block index, target offset |

A field becomes the target block's base plus the target offset. Whole disc
(`tools/inspect.ts`): 2,436 blocks have a table, 7,328 none, 0 unreadable; all 628,606
relocations (1,582 to another block) land inside their blocks.

What the relocations link (farm, by record type and field):

| field | points to |
|---|---|
| material `+0x6C` | four texture stages: texture slots |
| mesh `+0xE8` | its `meshdata` |
| `meshdata` `+0x08` | its material list (`+0x0C` count): pointers to material records |
| terrain `+0xB4` | a list of material pointers after the record |
| `Lod` `+0xC0` | its children, after the record: terrain, meshes, models, skins |
| model (`0x2C84BEFF`) `+0xC4` | its parts, 8-byte items, the mesh at `+4` (`+0xC8` count) |
| model `+0xC0` | an embedded `0xBA81AC90` record of the model's name: a node hierarchy (entries of class `0xE3554C44`), probably the skeleton |
| placement entry `+0x14` | its object (`Lod`, `instances`); `+0x10` a node in the same container |
| `instances` | see "Instances" |

### Placement

After the `world` record, a run of 64-byte entries:

| offset | |
|---|---|
| +0 | class CRC, `0xE3554C44` in every entry seen |
| +4 | name: a `Lod` (and its top-detail terrain, of the same name) or an `instances` record |
| +8 | five words, zero |
| +28 | position, 3 f32, world space |
| +40 | three words; `+52` 1.0f, 1.0f; `+60` `0x2000` |

An entry places its `Lod` by translation: the terrain piece's local vertices plus the
entry's position. Checked two ways:
- every `Lod` node the game draws, converted to world space within one view, sits at
  its entry's position: 193,347 of 193,349 consecutive same-view draws agree, worst
  0.088 (the two misses straddle a camera move);
- the GPU's terrain translations (`DAH_GPU_INPUT_LOG` constants, registers 36-39, 150 s
  capture) differ pair by pair exactly as the entries do: 321,923 of 321,923
  same-frame pairs.

Every entry in all six levels names a `Lod` with its terrain or an `instances` record
(farm 118 + 90, santa 56 + 358, union 55 + 43, rockwell 121 + 341, capitol 98 + 261,
area42 92 + 654); positions are checked against the game on the farm only. An `instances` entry places
its record's instances ("Instances"). **Game objects are not in the entries**: the 24
`Lod`s the game drew without one appear at several positions each and some move. They
are referenced by `type` records ("Objects").

### Materials

A draw group's material index counts into a run of consecutive `material` records:
- a mesh drawn under a `Lod` uses the run after the `Lod`'s top-detail mesh (the mesh
  whose own name is the `Lod`'s), shared by every level of detail; its `meshdata` (16
  bytes: type, name, a list pointer, a count) gives the run's length. All 31 `Lod`
  lists the game used match.
- a part of a model (a `0x2C84BEFF` record, whose last word counts the part meshes that
  follow it) uses the first run after the part: 122 of 133 parts match. For the other
  11 (1,014 of 27,270 section draws) the run is elsewhere.
- `meshdata` records sit next to their run: 143 of 197 farm `meshdata` are followed by
  exactly `count` materials, 52 preceded by them.

A material's texture stages are pointers to texture slots on load (relocated), turned
into texture indices by `0x0E6840` (the slot caches its index in word 5's low half; the
table at `0x27E73C` has 20-byte entries, the slot pointer at `+4`). Through the
relocations every stage of every material the game drew resolves to the texture the
game used: 161 of 161 (`web/assets/tools/verify-scene.ts`; for 22 the material has
copies and not every copy's stage is the one drawn).

Terrain: `+0xB4` its material list, `+0xB8` the count. A terrain draw group's material
word is the index in its low byte and the pass in its high byte (`0x201`: material 1,
pass 2). Pass 0 is opaque. In the game's frame, the later passes are drawn with
source-alpha blending and no depth write: 47 of the 73 draws whose material is
drawn in a later pass somewhere; the other 26 are not blended, not yet explained
(some of those materials are pass 0 in other pieces). The viewer
weights them by vertex alpha × texture alpha (shader 0, below): pass 0's vertex alpha
is all 1; the later passes carry their weight there. Pass 3, and some of passes 1 and
2, use dark, mostly transparent textures (flags `0x3000`). About 13% of terrain vertices have a
blue-tinted colour (the colours equal what the game's draws fetch: `verify-gpu.ts`).
Doubled, as shader 0 does, they show as blue-grey patches the game does not show. The
terrain's vertex program or combiner, not yet found, must account for that.

#### Blending

`0x0E5C00` applies a material:

| field | content |
|---|---|
| `+0x7C` | flags: `0x4000` no culling; `0x1000`/`0x2000` texture address modes |
| `+0x84` | pixel shader: an index into the shader table at `0x27DEFC` |
| `+0x68` | opacity, and the cutout alpha reference: 256 − 255 × opacity |
| `+0x1C` | reflection strength, PS constant c0.w |

The pixel shaders (240-byte `D3DPIXELSHADERDEF`s, created at `0x0E5870`):

| shader | computes |
|---|---|
| 0 | colour 2 × vertex × texture; alpha vertex × texture |
| 1 | vertex colour |
| 3 | shader 0 plus a reflection map on stage 1, scaled by c0.w² |
| 4 | the reflection, masked by texture alpha |

`0x0EA010` picks the blend class from the flags, the opacity and the stage-0 texture's
alpha (slot word 4: 2 cutout, 3 full alpha). `0x0EAAE0` turns the class into GPU
state. `Materials.blend()` gives the result:

| kind | rule | the game draws it |
|---|---|---|
| special | flags `0x80000` | a pass through a render target |
| opaque | word 4 ≠ 3 (or flags `0x40000`), no `0x700` flags, opacity ≥ 1 | no blend, alpha test at `0x40`, depth write |
| cutout | the same with word 4 = 2, or no `0x700` flags and word 4 = 2 | no blend, alpha test, depth write |
| blend-test | flags `0x800` | source alpha |
| additive | otherwise, with flag `0x100` | ONE + ONE, no depth write |
| blend | otherwise | source alpha, no depth write |

Opaque and cutout with opacity < 1 become blended at queue time (`0x0E9ED0`).

Against the game's draws in one frame of the farm (`web/assets/tools/verify-blend.ts`:
each draw's texture is found on the disc by its bytes, then the materials that use it;
a draw counts only when all of them have the same kind):

| kind | game draws |
|---|---|
| opaque | 72 no blend; 40 source alpha; 1 no blend, no depth write |
| opaque, terrain pass 0 | 70 no blend |
| cutout | 66 no blend; 8 source alpha |
| additive | 34 additive, 34 of 34 |
| blend | 22 source alpha, 22 of 22 |

The 48 opaque and cutout draws that the game blends have not been explained. Neither
the flags nor the textures account for them; a per-object fade is a guess, not
checked. Where the `0x100` flag turns into ONE/ONE was measured against the game, not
found in the code. The lamp quads on the vehicles are additive glows: their nearly
black texture adds little.

Draw lists, against the game (same tool): a mesh with a `meshdata` uses its list, 26 of
26. A model's parts have none: the caller supplies their list at draw time; the run of
materials after the part gives it for 123 of 154. Model parts are the moving actors
(characters, animals, vehicles).

### Instances

An `instances` record (228 bytes) is a small mesh drawn many times: fences and
ground cover on the farm (the viewer draws them at their entries, and the fence lines
appear where the game has them, along the road and around the fields):

| field | |
|---|---|
| `+0xB4` | its material (relocated) |
| `+0xB8`, `+0xBC` | two floats (50, 60 / 30, 40): probably fade distances |
| `+0xC0` | instance count |
| `+0xC4` | the instances: 80 bytes each, a 3x4 matrix (translation in the fourth column, relative to the placement entry), an RGB colour, a word |
| `+0xC8` | vertex count (low half), index count (high half) |
| `+0xCC` | vertices, 24 bytes: position, UV, a word (0..7: eight copies of the vertices follow, probably one per instance in a batch of eight) |
| `+0xD0` | 16-bit indices, a triangle strip |

Several records share one mesh. They draw through their own path, not the mesh or
`Lod` draw methods.

### Objects

Trees, bushes, rocks, buildings and actors are **objects**: 84-byte records on disc,
in the unnamed data after other records (so no directory entry names them), used in
place once loaded. `web/assets/src/objects.ts` reads them.

| offset | content |
|---|---|
| +0x00 | 0 or 1 on disc (the class's vtable once loaded); see below |
| +0x04 | a number; +0x08, +0x0C two words |
| +0x10 | position, 3 f32, world space |
| +0x1C | rotation: unit quaternion, 4 x int16 / 32767, order x y z w |
| +0x24 | uniform scale, f32 |
| +0x3C | pointer (relocated) to its `type` record |

A type record holds a relocated pointer to the `Lod` that draws it.

How it was found: a watchpoint on a type's relocated `Lod` pointer caught its readers;
one of them, `0x0AAE80` (thiscall), is each object's per-frame visibility check, and a
hook there (`DAH_SCENE_TRACE`, `O` lines) logged every object it ran on. Checked on the
farm route (150 s, 0 `Warning:` lines):

- the 746 objects the game ran are all such records on disc, byte for byte;
- located in world space (relative to a terrain draw in the same view), every Lod draw
  of theirs sits on one: 9,872 of 9,872, with the rotation and scale above;
- whole level, by structure (type pointer at +0x3C, a unit quaternion, a finite
  position): farm 808, santa 2,362, union 1,801, rockwell 1,288, capitol 2,113, area42
  2,609. On the farm every object's type has a `Lod`; its top detail is a `mesh` for
  659 (scenery), a `model` for 65 and a `skin` for 84. Other levels have types with no
  `Lod` (union 397), not yet looked at.

**+0x00 is 1 for a few objects** (farm 20, santa 110, capitol 75, rockwell 68, union
122, area42 65, cptlboss 56; no other value occurs). These are the farm's buildings:
the barns, the house, the boathouse with its dock on the pond. Thirteen of the farm's
are a layer's entries (the "other entries" a layer listed before this was known). They
never run through the visibility check above (none of the 746 `O` lines), but the game
draws them: on the farm route, three of them that came into view (types `53CE403D`,
`20C431BC`, `B4C5ABCA`) have `Lod` draws located in world space at their records'
positions, within 0.3 (mean over the frames drawn). The others did not come into view on that route; their rotation
is read as for the rest and was checked only by eye. What 1 selects is not known.

### Models

A `model` (`0x2C84BEFF`, 208 bytes) is rigid parts on a node hierarchy: vehicles,
tanks, carts and the like.

- `+0xC4` its parts, 8-byte items: a node index, a relocated pointer to a `mesh`;
  `+0xC8` the count.
- `+0xC0` the hierarchy record: `+0x08` its nodes, the low half of `+0x0C` their
  count; four (pointer, count) lists at `+0x18`, `+0x20`, `+0x28`, `+0x30` (the last
  is the material list).
- A node, 56 bytes: `0xE3554C44`, its name, its parent's, its first child's and its
  next sibling's names (0 for none), position (3 f32) at `+0x14`, a unit quaternion
  (x y z w, f32) at `+0x20`, a scale at `+0x30` (`-1` with a 180-degree turn: a
  mirrored part).
- A part's pose is its node's chain of parents (`objects.ts`, `modelParts`).

All 101 nodes of the farm's 8 models have a unit quaternion. Drawn this way, every
farm vehicle assembles: wheels in the wheel wells, beds and tarps in place.
**Not checked against the game's draws**: the parts are built at load (`0x0F71D0`
reads the parts list once per object), and their per-frame draws are not reached by
the scene hooks, which see indirect calls only. The large flat quads at the lamps are
additive glows ("Blending").

### Lods: clip table and property table

The Lod load method `0x0F2F10` fetches `+0xE4` as a record of type `0xBAB1E5A5`
(animation) and files it with `0x0CE770` as the Lod's clip table - the skin clip
table's layout (a mask, then (name, clip) pairs from +4). A model's own `+0xCC` is a
clip table too, filed under the model's name by `0x0F71D0`; the top detail is named
like its Lod, so both land under one key (the filer keeps the first). For the jetpack
(Lod `5DC7746C`) the two tables name the same eight clip records. Details at `+0xC0` (count
`+0xC8`), `+0xC4` the skeleton owner, `+0xCC..+0xE0` six floats. The base load
`0x0E7860` (every record) registers `+0xA0`, a property table (kind word, mask, then
(key, pointer to a crc list) pairs), under the object's name with `0x0D3910`.

### Prop types: the message table

A prop's type record (kind `0x1D9D48EC`, e.g. `22A0C6A1`, ASCII
`PropType_alien_hoverpack` at `+0x1A4`) has at `+0x1D0` a message table: a count,
then (message crc, pointer to a response list). A list is a count then 0xC-byte items
`{kind, crc, node}`: `kind & 0xF0` 0x10/0x30 start an effect (a `particle` record) at
the node, 0x20 forwards/stops another message; 0x13 items name keys of the Lod's
property table. Dispatcher: `0x10CD40`, reached from the prop's `announce` (vtable
+0x6C, `0x1095A0`). Details and the jetpack's table: issues/041.

### Skins

A `skin` (`0x7C6FF505`, 212 bytes) is a skinned character or animal. Its class's load
method is `0x0F0B50` (vtable `0x234220`, factory `0x0E1290`).

- `+0xC0` its skeleton, the same hierarchy record as a model's (38 nodes for a cow);
  `+0x30` there is its material list.
- `+0xC4` a hash table (a mask, then (name, pointer) pairs) of animations.
- `+0xC8` names its geometry, a record of kind `0x72C7D314` at the start of its own
  block; `+0xCC` the number of sections. (10 farm skins carry `0xFFFFFFFF` there and
  name something of kind `0x72C33FC2` at `+0xD0`, registered as a D3D resource; none
  is an object's top detail.)
- Section headers, 32 bytes each from the start of that record, pointers relocated
  through the block's own table: `+0x00` vertices, `+0x04` indices (u16, one strip),
  `+0x08` a second stream (some sections, not read), `+0x10` vertex count, `+0x14`
  index count, `+0x18` stride (u16, 40), `+0x1A` batch count, `+0x1C` the batches.
- Vertex, 40 bytes: position 3 f32, normal 3 f32, 4 weight bytes (sum 254 or 255),
  4 bone bytes, uv 2 f32. A bone byte / 6 is the entry in the batch's palette (all
  multiples of 6, all below 6 x the palette size, in all 136 farm batches); the
  palette entry gives the node.
- Batch, 142 bytes: a bone count, up to 32 (node, palette slot) u16 pairs, then six
  u16: vertex start, vertex count, index start, index count, primitives, material.
- A Lod's lower-detail skins have no hierarchy of their own (`+0xC0` none): they use
  the top skin's, whose material list covers every index they use.

Checked on disc (`web/assets/src/skin.ts`): farm 45, santa 48, area42 32 skins with
geometry; in each, the batches tile the strip exactly, every index is below the
vertex count, every vertex's weights sum to 1, and every material index fits the
list. Bound to their skeleton (bind matrices = inverse rest poses) they draw
unchanged at rest, so the positions are the rest pose in object space.

### Animation

A skin's `+0xC4` is a hash table: a mask, then (name, clip) pairs; the skin's load
method hands it to `0x0CE770`, which files it in a global table by skin name. The
key decoders were read from the code: `0x0CD0B0` (positions), `0x0CCFF0` (rotation
unpacking), `0x0D5B00` (slerp). Reader: `web/assets/src/anim.ts`.

- Clip: `+0x04` tracks, `+0x08` count; `+0x0C` 80-byte **texture-anim** items, `+0x10`
  count (not "event items": `0x0CB490`'s second loop looks each item's first word up
  among the skin's material names at `+0x84` with `0x0E1B10`, takes the material with
  `0x0E1B50` and evaluates the item on it with `0x0CEB80` - so a clip animates
  materials as well as bones; every jetpack clip has six, one per material
  71BBC604 F9AD4EEC 62106FF7 1A70CFB2 BD32E86C 449FA96B, the rest of each item
  (pointer, count) pairs; not decoded); `+0x14` curve blocks (12 B), `+0x18` count;
  `+0x30` duration in seconds. Key times are u16 frames at 60 Hz (`0x232960` = 1/60).
- Track, 36 bytes: the node's name; `+0x04` position keys, `+0x08` count; `+0x0C`
  rotation keys, `+0x10` count; `+0x14`..`+0x20` two more (pointer, count) channels,
  used by few tracks, not read.
- Position key, 20 bytes: frame, then value, in-tangent, out-tangent, each three
  int16 x 0.001. Between keys a cubic Hermite with the first key's out-tangent and
  the second's in-tangent.
- Rotation key, 8 bytes: frame, then four 12-bit signed values x 0.0005 packed in six
  bytes: x the low 12 bits of the first u16, z and w those of the second and third,
  y the three top nibbles (first, second, third, low to high). A quaternion x y z w.
- Values replace the node's local transform.

Checked on disc: of the 1,647 farm clips with tracks, every clip with a duration ends
its last key at exactly duration x 60 (1,624 of 1,624); every rotation track's frames
rise; all 746,469 rotation keys on farm and santa are unit length (within 0.004). Bones
below the root keep their rest length in 97% of position keys (20,854 of 21,505); the
rest are the root, which moves. The cow's root key 0 equals its rest pose. The viewer
plays clips on the farm's skins: cows stand and trot, the officer walks. **Not checked
against the game**: which clip an object plays.

### Bone palette

The game skins on the GPU, and what it hands the vertex program is now measured (farm
route `farm_jetpack`, 150 s, batches at flips 2374 and 2578; `DAH_GPU_INPUT_LOG` with
`DAH_GPU_INPUT_FRAMES` to capture a chosen frame).

- A skinned batch's **input vertices are the rest pose**. Crypto's 1262-vertex batch
  (`0xADAE0249`, section 0 batch 1) fetches first vertex `0x1.b3c5bep-2, 0x1.ed5ae2p-7`
  = `0.42555868, 0.015055954` against the disc's `0.42555901, 0.01505600`.
- Two traps in that capture, both of which cost time: the log prints vertices with C's
  `%a`, and `parseFloat("0x1.b3c5bep-2")` is **0**, silently - so a matcher written with
  `parseFloat` reports "no matches" forever. And a batch is **not** identified by its
  vertex count: level geometry shares counts with skin batches, so a match has to
  reproduce the disc's rest position for that batch's first vertex.
- The **bone palette is at constant register c[86], three float4 registers per bone, in
  the batch's own bone order** - the bone byte / 6 indexes the batch's `(node, slot)`
  list, and that index is the palette slot. Proof, and it is pose-free: at flip 2578 all
  ten of Crypto's batches were drawn, 45 batch pairs share bones, and at c[86] all 64
  shared-bone comparisons are **bit-identical**. Every other offset disagrees by ~0.8.
  (`web/assets/tools/palette-align.ts`.)
- **Bind matrices are the inverse rest world pose**, as was assumed. A bone with no clip
  started yet reads *exactly* the identity: skin `192560F4`'s single-bone batch at flip
  2374, its first clip not until 3397, worst element off identity `0.00e+0`
  (`web/assets/tools/palette-statics.ts`, which reports every skinned batch drawn and
  how far its palette is from the identity). Two other
  batches of the same skin at the same frame read `2.0e-3` - a real ~0.1 degree, so
  **some bones carry small motion that does not come from `0x108EA0`**. The traced clip
  entry is not the only thing that poses a skeleton.
- Still **not** reproduced: the game's palette from our clips and hierarchy. Best
  worst-element error is ~1.6 where a true match is ~1e-3, across every matrix ordering,
  palette offset and phase tried (`tools/palette-channels.ts`). What the trace does
  establish is that the two channels are **bone-disjoint** - on Crypto's 29-bone batch,
  11 bones belong to channel 0 and 18 to channel 1, none to both, none to neither - so
  there is no blend rule to model, and the gap is in which clips are playing and at what
  phase, not in the skinning.

The renderer never builds a palette: it sets bone local transforms from the clip tracks
and three.js computes the inverses at bind time, which is the same convention the game
measurably uses. So the skins animate under a convention that matches; what remains
unverified is the clip choice.

Other records seen on the way:
- The scripts do **not** spawn objects: the farm route's 147,045 binding calls include
  no `Spawn` / `SpawnType`.
- `0x1A8F3D2D` (7 on the farm) hold `0xE3554C44` entries with zero positions and runs
  of 40-byte records with world positions (probably AI paths). `0xFE55FFAF` (one) is
  the layer table ("Layers").

### Layers

Not every placed object is in the level from the start. On the farm, 62 of 808 never
reach the per-frame visibility pass (`0x0AAFF0`, the vtable slot at `0x22AF14`, which
calls the check at `0x0AAE80`). That pass runs on every live object, so these 62 are
never put in the live list at all. They are the police, army and extra vehicles and
people the viewer used to draw. What keeps them out is **layers**, which mission
scripts start by name (`mission.StartLayer`, `<object>.StartLayer`; the layer manager
at `[0x25B164]`, `docs/lua-api.md` "Layers").

`web/assets/src/layers.ts`. The level's layer table is the record of type `0xFE55FFAF`
(one on the farm), the manager's `[+0x50]`:

| offset | |
|---|---|
| +4 | the layer count |
| +8 | that many relocated pointers to layer definitions |

A definition:

| offset | |
|---|---|
| +0 | the name's CRC |
| +4, +8 | `n` and the slice stamp, written when the layer starts |
| +0x14 | the entry count |
| +0x18 | the entries, relocated pointers: placed objects, or records of another class (not read) |

Checked against the game (`web/assets/tools/layers-from-trace.ts`). The scene trace
logs every layer start at `0x065630` (`Y` lines, with the defined list) and every
object the visibility pass reaches (`V` lines). Farm, one run of
`tools/routes/farm_from_title.txt`, 200 s, 0 `Warning:` lines:
- **Layers:** 10 defined. The game started 2, both found on the disc by name:
  - `default`, which the engine starts itself (`docs/lua-api.md`, "Layers"), with 43
    objects;
  - one the ignition script starts, with 13 entries of the other class.
- **Placed objects, by layer:**

  | placed objects | count | live |
  |---|---|---|
  | in no layer | 711 | 709 |
  | in the started layers | 43 | 37 |
  | in the 8 layers not started | 54 | 0 |

- **Not live yet:** the 6 in a started layer are consistent with the manager's range
  and spawn-chance test (`docs/lua-api.md`), not checked.
- **Unexplained:** the 2 in no layer that never went live.

The tool writes the started layers to `game_files/captures/<group>/layers.json`. The
viewer shows an object in a layer only while its layer is on, and each layer has a
switch. Which layers are on:
- with `?engine=1`, the ones the headless engine has started, running the level's
  mission in the page;
- otherwise, a served capture's;
- otherwise, all.

### Which clip plays

Clip tables are registered at load in a global registry (`0x002745B4`), keyed by name:
256 names at `+0x2C04`, their hash tables at `+0x3404`. Three loaders register:
- skins (`0x0F0850`, the table at `+0xC4`);
- models (`0x0F71D0`);
- an actor record (`0x0F2F10`), whose table is a separate record of type
  `0xBAB1E5A5`, named at its `+0xE4`.

A clip starts on one of an animator's four channels at `0x0CC780` (thiscall: clip,
name, channel, two floats). Two callers look the clip up by name first:
- `0x108EA0`, through a controller: `+0` the owner, a skin instance (its `+4` the
  skin's name, its `+0x18` the hierarchy, its `+0x20` the position), `+8` the
  animator;
- `0x0FAF70`, on a scene node.

`DAH_SCENE_TRACE` logs all three (`C`, `P`, `A` lines; `src/dah_scene_trace.c`).
`web/assets/tools/clips-from-trace.ts` matches each controller's owner to the placed
object with the same skin at the same position (within 0.01). It writes, per object
and per skin, the clip started most often, as JSON under `game_files/captures/`. The
viewer reads `captures/<group>.clips.json` if the dev server serves one.

Farm, one run of `tools/routes/farm_from_title.txt`, 200 s, 0 `Warning:` lines:

| | count |
|---|---|
| clip starts (`C`) | 5,344 |
| through a controller (`P`) | 428 |
| on a farm skin, the name in its table | 363 (4 not in it, 61 not a farm skin) |
| skin instances | 8, 7 matched to a placed object |
| placed skin objects with a clip seen | 25 of 84: 7 by object, 18 by their kind |

The other 59 placed skin objects started no clip through either caller in that
window. Whether they animate later, through another path, or not at all is not
known. The instances not matched had moved before their first clip. Starts on
models and on characters that are not placed in the level make up most of the rest.
4,726 of the 4,758 starts through `0x0FAF70` are on one scene node; what it is has
not been worked out.

#### Locomotion: the speed-band table

Walking, jogging and running are not state clips: they are data in the **character
type record** (type `0x1D9D48EC`, the entry named after the skin - Crypto is
`0xADAE0249`), loaded as-is, which `locomotion_drive` (`0x056DC0`) reads at the same
offsets. Two tables of the same shape, at `+0x2E8` (on foot) and `+0x350` (selected by
the owner's byte `+0x2C`):

| offset | field |
|---|---|
| `+0x00` x4, stride `0x18` | band: ch0 clip, ch1 clip, alternate ch0, alternate ch1, natural speed (float), lower speed (float) |
| `+0x60` | margin (float): hysteresis above the next band's lower |
| `+0x64` | count (int) |

Also in the record: `+0x1D8`, the rate per second of the speed blend that feeds it
(`blend_toward` on owner `+0x2A0` toward the horizontal speed). The farm's Crypto has
four bands, `0.05 / 0.8 / 2.5 / 4.3` lower, `0.63 / 1.0 / 2.2 / 6.7` natural, every
pair in the skin's own clip table, both halves one duration, all with the loop bit
(clip `+0x2C` bit 1).

How it is used (`src/readable/locomotion.c`, TS in `web/headless/src/locomotion.ts`):
`speed_band_select` (`0x0883A0`) keeps the current band inside
`(lower, next lower + margin]` and otherwise rescans; the pair goes on channels 0/1
through `0x07DDE0` (a band change starts the new clips at the old one's phase);
channel 0 plays at `speed / natural`; channel 1 follows within 0.1 of a cycle and runs
up to twice as fast to catch up. The animation state machine enters locomotion (state
`0x1E`, `0x057220`) above `band0.lower + margin` and leaves it below `band0.lower`.

A trace trap hid this: the `N` line printed `0x07DDE0`'s *second*
argument as the clip. It is the secondary animator's clip, 0 on foot, so locomotion
looked like "clip 0 every frame". The line now carries the clip as `c`.

### Camera

What the vertex programs do with the camera (read from their GLSL translation:
`DAH_GPU_VSH_DUMP=<dir>` saves each program the GPU path compiles): clip = c36..c39 ×
position, then divided by w, scaled by c2 and offset by c1 to the screen. So c36–c39
are projection × view × the draw's own placement. For a draw placed without
rotation:
- c36 = fx × right;
- c37 = fy × up;
- c39 = forward;
- the fourth column is that frame applied to (placement − eye).

c28–c30 hold the camera's world matrix in most draws, but the terrain program does not
read it.

`web/assets/tools/camera-from-capture.ts` takes a capture with `DAH_SHOT_AT` (the log
now says which flip each image is), `DAH_GPU_INPUT_LOG` and `DAH_GPU_INPUT_ALL`. For
each image it writes the camera as JSON next to a copy of the image, under
`game_files/captures/<group>/`. The eye is found from the terrain draws: each draw's
first vertex finds its piece on the disc, the piece its placement.

Farm at 130, 160 and 190 s: 260 of about 472 draws are unrotated, and 113 terrain draws
give the same eye to within 0.0001. Vertical field of view 55.41°, aspect 4:3.

The viewer's `?match=<image>` renders from that camera, with the game's frame over it
(a slider) or beside it. The static scenery lines up with the game's frame: terrain,
grass, fences, trees. Vehicles and people stand where the level places them, the
player and the HUD are not drawn.

## Water

`world.GetWaterHeight` (`0x114C60`, selector `0x805C8C78`) returns `+0x34` of the object at
the world object's `+0x30` (`0x4F590`), or -1000 when there is none. On disc that comes from
a settings block the `world` record points to at `+0x20` (`web/assets/src/world.ts`, `water`):

| offset | contents |
| --- | --- |
| `+0x00` | `0x6ADE7843`, the CRC of `water`; the block after it (`+0xFC`) is the fog's |
| `+0xB4`, `+0xB8` | relocated pointers to two material records: an opaque ripple layer; a half-opaque one at 2x scale with a reflection texture on stage 1 |
| `+0xCC` | the water height, world z |

One height per level: the level is water wherever its terrain is lower. Farm 8, Santa 10,
Capitol 2.6, Rockwell and Union -1 (under the terrain), Area 42 has no block.
Checked on the farm: the running game's water object (read from memory, `RECOMP_PEEK`-style,
at the farm) holds 8.0, which is this block's `+0xCC`, the only 8.0 in it. Not decoded: the
other words from `+0x90` (the runtime copy reorders them), how the textures tile and scroll.

## Not yet known

- **Objects**: the words at +0x04..+0x0C and after +0x28; the types with no `Lod`.
- **Models**: part placement against the game's draws (the hooks do not reach them).
- **Skins**: the second vertex stream, the `+0xD0` kind, clip events, the two unread
  track channels; which clips are playing when the palette says the pose is not the
  rest pose (the palette itself and the bind are now measured, see "Bone palette";
  for the player, locomotion is now known - "Locomotion: the speed-band table").
  Clips for the 59 placed skin objects
  that started none in the captured window ("Which clip plays").
- **The 31 part lists** the run rule misses: the caller's list is not on the part.
- **Terrain colour**: the vertex program or combiner that keeps blue-tinted vertex
  colours from showing.
- **Layers**: the second entry class; the 2 farm objects in no layer that never go
  live; the layer table's word at +0 (15 on the farm).
- **Blending**: the opaque and cutout draws the game blends; where flag `0x100`
  becomes ONE/ONE in the code.
- The stride-20 layout, slot words 4, 5 and 8, the 6 oddly sized textures.

## Audio

The audio group (`blocks/audio/e`) holds every sound; levels hold none. Reader and
decoder: `web/assets/src/audio.ts`.

| type | what |
|---|---|
| `0x1520E7AF` cue | named by the CRC of the name scripts and cinematics pass. `+0x04` its sound list (pointers, at `+0x10`), `+0x0A` a volume percentage, `+0x0B` sound count << 2 |
| `0xDCC321D2` sound | `+0x04` i16 gain in hundredths of a dB, `+0x06` sample rate, `+0x14` channels, `+0x20` wave CRC, `+0x28` wave length |
| `0x270248B1` wave | Xbox ADPCM: per channel per 36-byte block, a 4-byte header (i16 sample, u8 step index) and 64 codes; stereo interleaves the codes in 4-byte runs |

185 waves are in the resident package; 5,208 are raw blocks of `soundstr.pkg`, one
per block, read by byte range. All 3,291 cues resolve: 5,729 sounds, every wave
present and its length matching the sound's. Cinematic event kind `0xD890A634` plays
the cue its value names.
