// string_crc (0x0D54A0, src/readable/strcrc.c): CRC-32/MPEG-2 of the lowercased
// string, seed 0. Asset, script and object names are looked up by it, and the
// dispatchers' selectors are this hash of the binding name.
//
// Both tables are rebuilt here, not copied: the CRC table is the standard MSB-first
// table for polynomial 0x04C11DB7, and the lowercase map is ASCII tolower. One quirk
// is kept: the engine indexes the map with a *sign-extended* byte, so bytes
// 0x80..0xFF read the 128 bytes in front of it, which are the last 32 CRC-table
// entries (little-endian).

const TABLE = new Uint32Array(256);
for (let i = 0; i < 256; i++) {
  let c = i << 24;
  for (let k = 0; k < 8; k++) c = c & 0x80000000 ? (c << 1) ^ 0x04c11db7 : c << 1;
  TABLE[i] = c >>> 0;
}
const HIGH = new Uint8Array(TABLE.buffer.slice(1024 - 128, 1024)); // what bytes >= 0x80 map to
// Uint32Array uses the platform's byte order; the engine's table is little-endian
if (new Uint8Array(new Uint32Array([1]).buffer)[0] !== 1) {
  for (let i = 0; i < 128; i += 4) HIGH.subarray(i, i + 4).reverse();
}

function lower(b: number): number {
  if (b >= 0x80) return HIGH[b - 0x80];
  return b >= 0x41 && b <= 0x5a ? b + 0x20 : b;
}

/** Hash bytes as the engine does (a Lua string arrives as bytes: Latin-1 per code unit). */
export function stringCrcBytes(bytes: Uint8Array, seed = 0): number {
  let c = ~seed >>> 0;
  for (const b of bytes) c = ((c << 8) ^ TABLE[lower(b) ^ (c >>> 24)]) >>> 0;
  return ~c >>> 0;
}

export function stringCrc(s: string, seed = 0): number {
  const b = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) b[i] = s.charCodeAt(i) & 0xff;
  return stringCrcBytes(b, seed);
}

export const hex8 = (v: number) => "0x" + (v >>> 0).toString(16).toUpperCase().padStart(8, "0");
