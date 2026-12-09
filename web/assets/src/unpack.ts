// The disc's package compression (docs/formats/pkg.md, "Packed block"), as the
// loader's decoder sub_0019ECB0 reads it:
//
//   u32 unpacked size, u32 packed size, then the stream. The stream is groups: a
//   32-bit big-endian control word, then the data for up to 30 tokens. Bits 31..2,
//   most significant first, are the tokens: 0 copies one literal byte; 1 is a
//   16-bit big-endian back-reference v with length (v >> (14 - n)) + 3 and distance
//   (v & (0x3FFF >> n)) + 1, n being the control word's low two bits. Decoding
//   stops when the output is full, which may be part-way through a group.

export class UnpackError extends Error {}

/** Decode the packed block at `src[start..]`. `expect` (the block table's unpacked
 *  size), if given, must equal the header's. */
export function unpack(src: Uint8Array, start = 0, expect?: number): Uint8Array {
  if (start + 8 > src.length) throw new UnpackError("no header");
  const dv = new DataView(src.buffer, src.byteOffset, src.byteLength);
  const outLen = dv.getUint32(start, true);
  const inLen = dv.getUint32(start + 4, true);
  if (expect !== undefined && outLen !== expect)
    throw new UnpackError(`unpacked size ${outLen}, block table says ${expect}`);
  const end = start + 8 + inLen;
  if (end > src.length) throw new UnpackError("stream runs past the file");
  const out = new Uint8Array(outLen);
  let i = start + 8, o = 0;
  while (o < outLen) {
    if (i + 4 > end) throw new UnpackError("stream ended early");
    const ctl = ((src[i] << 24) | (src[i + 1] << 16) | (src[i + 2] << 8) | src[i + 3]) >>> 0;
    i += 4;
    const n = ctl & 3;
    for (let bit = 31; bit >= 2 && o < outLen; bit--) {
      if (!((ctl >>> bit) & 1)) {
        if (i >= end) throw new UnpackError("stream ended early");
        out[o++] = src[i++];
      } else {
        if (i + 2 > end) throw new UnpackError("stream ended early");
        const v = (src[i] << 8) | src[i + 1];
        i += 2;
        const len = (v >> (14 - n)) + 3;
        const dist = (v & (0x3fff >> n)) + 1;
        if (dist > o) throw new UnpackError("back-reference before the start");
        for (let k = 0; k < len && o < outLen; k++, o++) out[o] = out[o - dist];
      }
    }
  }
  return out;
}
