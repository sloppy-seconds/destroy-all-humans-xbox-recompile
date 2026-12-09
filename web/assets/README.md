# web/assets

Reads Destroy All Humans!' disc formats in TypeScript, in node and the browser, from
the player's own disc. Holds no game data. The formats: `docs/formats/assets.md`.

- `src/dir.ts`, `src/group.ts`, `src/unpack.ts`: the group directory, its blocks, the
  package compression
- `src/texture.ts`: texture slots and data; NV2A swizzle, DXT1/5 and the 16/32-bit
  formats to RGBA8
- `src/geometry.ts`: geometry buffers and terrain pieces, their draw groups
- `src/world.ts`: the world record's placement entries (checked)
- `src/material.ts`: which materials a mesh's draw groups use; a material's texture

```
npm test                                   # synthetic data only
node tools/inspect.ts [game_files/blocks]  # every check, the whole disc, counts only
node tools/verify-gpu.ts <capture dir>     # against what the game gave the GPU
```

`verify-gpu.ts` reads a capture from the recompiled game:
`DAH_GPU_TEX_LOG=4000 DAH_GPU_TEX_RAW=<dir>/tex DAH_GPU_INPUT_LOG=<dir>/inputs.txt`
on any route (`tools/routes/farm_from_title.txt`).
