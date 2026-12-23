// The movie decoder (src/movie-decode.ts) against FFmpeg, on the player's own disc:
// skipped when game_files/movies or ffmpeg is not there. Prints numbers only.
import { test } from "node:test";
import assert from "node:assert/strict";
import { existsSync, openAsBlob, readdirSync } from "node:fs";
import { execFileSync } from "node:child_process";
import { resolve } from "node:path";
import { openMovie } from "../src/movie-decode.ts";

const DIR = resolve(import.meta.dirname, "../../../game_files/movies");
const movies = existsSync(DIR) ? readdirSync(DIR).filter((n) => n.endsWith(".bik")).sort() : [];
const hasFfmpeg = (() => { try { execFileSync("ffmpeg", ["-version"], { stdio: "ignore" }); return true; } catch { return false; } })();
const skip = !movies.length ? "no game_files/movies" : !hasFfmpeg ? "no ffmpeg" : false;

/** the first `n` frames' video (yuv420p) and the first track's audio (f32le, interleaved) */
function ffmpeg(path: string, n: number) {
  const video = execFileSync("ffmpeg", ["-v", "error", "-i", path, "-map", "0:v:0", "-frames:v", String(n),
    "-f", "rawvideo", "-pix_fmt", "yuv420p", "-"], { maxBuffer: 1 << 30 });
  const a = execFileSync("ffmpeg", ["-v", "error", "-i", path, "-map", "0:a:0", "-t", String(n / 25),
    "-f", "f32le", "-"], { maxBuffer: 1 << 30 });
  return { video, audio: new Float32Array(a.buffer, a.byteOffset, a.length / 4) };
}

test("every movie opens: Bink 1, sizes, frame rates and audio from the header", { skip }, async () => {
  for (const name of movies) {
    const m = await openMovie(await openAsBlob(`${DIR}/${name}`));
    const i = m.info;
    assert.ok(i.width > 0 && i.height > 0 && i.frames > 0 && i.fps > 20, `${movies.indexOf(name) + 1}`);
    assert.ok(i.audio && i.audio.channels >= 1, `${movies.indexOf(name) + 1}: audio`);
  }
});

test("three movies' first 100 frames: video within 1 level of FFmpeg, audio scaled to it", { skip }, async () => {
  const N = 100;
  for (const name of [movies[0], movies[Math.floor(movies.length / 2)], movies[movies.length - 1]]) {
    const path = `${DIR}/${name}`;
    const ref = ffmpeg(path, N);
    const m = await openMovie(await openAsBlob(path));
    const fb = m.info.width * m.info.height * 3 / 2;
    const ch = m.info.audio!.channels;
    let maxDiff = 0, sq = 0, sig = 0, at = 0;
    for (let k = 0; k < N; k++) {
      const f = await m.next();
      assert.ok(f, `frame ${k}`);
      assert.equal(f.yuv.length, fb);
      const r = ref.video.subarray(k * fb, (k + 1) * fb);
      for (let p = 0; p < fb; p++) maxDiff = Math.max(maxDiff, Math.abs(f.yuv[p] - r[p]));
      for (let s = 0; f.audio && s < f.audio[0].length; s++) {
        for (let c = 0; c < ch; c++, at++) {
          if (at >= ref.audio.length) continue;
          const d = f.audio[c][s] - ref.audio[at];
          sq += d * d; sig += ref.audio[at] * ref.audio[at];
        }
      }
    }
    assert.ok(maxDiff <= 1, `video max difference ${maxDiff}`);
    const snr = 10 * Math.log10(sig / (sq || 1e-30));
    assert.ok(snr > 90, `audio SNR ${snr.toFixed(1)} dB`);
  }
});
