// Record types, by the CRC the directory stores (string_crc of the type's name,
// src/crc.ts). The names are the ones whose CRC matches: strings in the executable
// ("mesh", "Lod", "type", "Lua", "stimulus", "world", "thoughts") or a name tried
// and matched ("texturedata", "material", ...). Unmatched types keep their CRC.

export const T = {
  texturedata: 0x3be99284,
  material: 0x9709513e,
  mesh: 0x9805a0a6,
  meshdata: 0x48c2fd5f,
  lod: 0x6fc132f2,
  skin: 0x7c6ff505,
  terrain: 0xb31c6654,
  instances: 0xa3c936af,
  animation: 0xbab1e5a5,
  animationprogram: 0x1a1b0485,
  particle: 0x13d4b6d6,
  font: 0x78d5cfd4,
  regions: 0xd0894ab3,
  type: 0x1d9d48ec,
  lua: 0x42ef1fd7,
  stimulus: 0xc1927c00,
  world: 0x59ce7bcb,
  thoughts: 0xed5f16b8,
  /** name not known: a geometry buffer (indices, then vertices), referenced by meshes */
  geometry: 0x5b99558d,
  /** name not known: a terrain patch's geometry, 24-byte header then indices and vertices */
  terrainGeometry: 0x5ee233e1,
  /** name not known: a model, a node whose last word counts the part meshes it lists */
  model: 0x2c84beff,
} as const;

const NAMES = new Map<number, string>(Object.entries(T).map(([k, v]) => [v, k]));

export function typeName(crc: number): string {
  return NAMES.get(crc >>> 0) ?? "0x" + (crc >>> 0).toString(16).padStart(8, "0");
}
