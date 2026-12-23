// The disc's movies (movies/*.bik, Bink 1 revision i), decoded with unbikit: pure
// TypeScript, so the same code runs in the page's worker and in Node's tests.
//
// Checked against FFmpeg on all 23 of the disc's movies (2026-12-12): every frame
// count equal, video within 1 level per pixel (six frames of one movie have one or two
// pixels that differ by up to 255, which looks like a wrap where FFmpeg clamps), audio sample counts equal and, once scaled,
// ~110 dB SNR against FFmpeg's (19 movies; the 4 longest not run).
import { createBikDecoder, type BikFrame } from "unbikit";

/** unbikit's samples come out sqrt(32) louder than FFmpeg's (correlation 1.0000), past
 * +-1; this brings them to Web Audio's range. */
export const BINK_AUDIO_SCALE = 1 / Math.sqrt(32);

export interface MovieInfo {
  width: number;
  height: number;
  fps: number;
  frames: number;
  /** the first audio track, or null */
  audio: { rate: number; channels: number } | null;
}

export interface MovieFrame {
  index: number;
  /** planar 4:2:0, studio range (FFmpeg: color_range=tv): Y w x h, then U, then V at half size */
  yuv: Uint8Array;
  /** the first track's samples that came with this frame, one array per channel, scaled; null for none */
  audio: Float32Array[] | null;
}

export interface Movie {
  readonly info: MovieInfo;
  next(): Promise<MovieFrame | null>;
}

export async function openMovie(source: Blob | URL | Request): Promise<Movie> {
  const dec = await createBikDecoder(source);
  const h = dec.header;
  if (!h || !dec.isSupported) throw new Error(`unsupported Bink file (version ${h?.version}, revision ${h ? String.fromCharCode(h.subVersion) : "?"})`);
  const t = h.audioTracks[0];
  const info: MovieInfo = {
    width: h.width, height: h.height, fps: h.fps, frames: h.numFrames,
    audio: t ? { rate: t.sampleRate, channels: t.numChannels } : null,
  };
  const yuvBytes = h.width * h.height + 2 * (h.width >>> 1) * (h.height >>> 1);
  let prev: BikFrame | null = null;
  let index = 0;
  return {
    info,
    async next() {
      const f = await dec.getNextFrame(prev);
      if (!f) return null;
      prev = f;
      // copied: the decoder reuses its buffer, and the copy is transferred to the page
      const yuv = f.videoFrame ? f.videoFrame.yuv.slice(0, yuvBytes) : new Uint8Array(0);
      const track = f.audioTracks.find((a) => a.header.trackId === t?.trackId) ?? f.audioTracks[0];
      let audio: Float32Array[] | null = null;
      if (track && track.blocks.length) {
        const ch = track.blocks[0].length;
        const len = track.blocks.reduce((s, b) => s + b[0].length, 0);
        audio = Array.from({ length: ch }, () => new Float32Array(len));
        let at = 0;
        for (const b of track.blocks) {
          for (let c = 0; c < ch; c++) {
            const src = b[c], dst = audio[c];
            for (let i = 0; i < src.length; i++) dst[at + i] = src[i] * BINK_AUDIO_SCALE;
          }
          at += b[0].length;
        }
      }
      return { index: index++, yuv, audio };
    },
  };
}
