# web/assets

Reads Destroy All Humans!' disc formats in TypeScript, in node and the browser, from
the player's own disc. Holds no game data. The formats: `docs/formats/assets.md`.

- `src/dir.ts`, `src/group.ts`, `src/unpack.ts`: the group directory, its blocks, the
  package compression
- `src/texture.ts`: texture slots and data; NV2A swizzle, DXT1/5 and the 16/32-bit
  formats to RGBA8
- `src/geometry.ts`: geometry buffers and terrain pieces, their draw groups
- `src/world.ts`: the world record's placement entries (checked)
- `src/reloc.ts`: the pointer relocations
- `src/material.ts`: material lists (meshes, terrain) and texture stages
- `src/instances.ts`: `instances` records (fences, ground cover)
- `src/objects.ts`: placed game objects (position, rotation, scale, type, Lod); model hierarchies and parts
- `src/skin.ts`: skinned geometry (sections, 40-byte vertices, bone batches)
- `src/anim.ts`: animation clips (Hermite positions, packed quaternions)

```
npm test                                   # synthetic data only
node tools/inspect.ts [game_files/blocks]  # every check, the whole disc, counts only
node tools/verify-gpu.ts <capture dir>     # against what the game gave the GPU
node tools/verify-blend.ts <capture dir>   # material blending against the game's draws
node tools/clips-from-trace.ts <scene.txt> <group dir> <out.json>   # clips the game played
node tools/camera-from-capture.ts <capture dir> <group dir> <out dir>  # the game's camera per screenshot
node tools/layers-from-trace.ts <scene.txt> <group dir> <out.json>     # the layers the game started
node tools/player-from-trace.ts <trace.txt> <nth switch> <out.json> [camera.json]  # where the player stood
node tools/verify-scene.ts <scene.txt>     # material lists and textures against DAH_SCENE_TRACE
```

`verify-gpu.ts` reads a capture from the recompiled game:
`DAH_GPU_TEX_LOG=4000 DAH_GPU_TEX_RAW=<dir>/tex DAH_GPU_INPUT_LOG=<dir>/inputs.txt`
on any route (`tools/routes/farm_from_title.txt`).
