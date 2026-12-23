// Decodes a movie off the page's thread (src/movie.ts drives it).
// in:  {open: Blob | string(url)}, then {want: n} for n more frames
// out: {info}, then {frame} (buffers transferred), {end}, or {error}
import { openMovie, type Movie } from "./movie-decode.ts";

let movie: Movie | null = null;
let busy = false;
let wanted = 0;

async function pump() {
  if (busy || !movie) return;
  busy = true;
  try {
    while (wanted > 0) {
      const f = await movie.next();
      if (!f) { postMessage({ end: true }); movie = null; break; }
      wanted--;
      const transfer: Transferable[] = [f.yuv.buffer];
      for (const a of f.audio ?? []) transfer.push(a.buffer);
      postMessage({ frame: f }, { transfer });
    }
  } catch (e) {
    postMessage({ error: String(e) });
  } finally {
    busy = false;
  }
}

onmessage = async (ev: MessageEvent) => {
  const m = ev.data as { open?: Blob | string; want?: number };
  if (m.open !== undefined) {
    try {
      movie = await openMovie(typeof m.open === "string" ? new URL(m.open) : m.open);
      postMessage({ info: movie.info });
    } catch (e) {
      postMessage({ error: String(e) });
    }
  }
  if (m.want) { wanted += m.want; void pump(); }
};
