// The player's disc: served by the dev server (DAH_DISC) or picked as a folder.

import { Group } from "../../assets/src/group.ts";
import { parseDir } from "../../assets/src/dir.ts";

export interface Disc {
  /** group paths under blocks/, e.g. "sites/farm" */
  readonly groups: string[];
  open(path: string): Promise<Group>;
  /** `length` bytes of a file under the disc folder, from `start` */
  range(path: string, start: number, length: number): Promise<Uint8Array>;
  /** a whole file under the disc folder */
  read(path: string): Promise<Uint8Array>;
  /** the Bink movies under movies/, by file name */
  readonly movies: string[];
  /** a movie for the player (src/movie.ts): the picked file, or a URL the page can fetch */
  movie(name: string): Blob | string;
}

const GROUPS = ["sites/farm", "sites/union", "sites/rockwell", "sites/capitol", "sites/santa", "sites/area42",
  "sites/cptlboss", "shell/main", "shell/intro", "system/transitn"];

export async function servedDisc(): Promise<Disc | null> {
  const cfg = await fetch("/disc-config").then((r) => r.json()).catch(() => ({ served: false }));
  if (!cfg.served) return null;
  const read = async (p: string) => {
    const r = await fetch("/disc/" + p);
    if (!r.ok) throw new Error(`${p}: ${r.status}`);
    return new Uint8Array(await r.arrayBuffer());
  };
  const groups: string[] = [];
  for (const g of GROUPS) {
    const r = await fetch(`/disc/blocks/${g}/${g.split("/")[1]}.dir`, { method: "HEAD" });
    if (r.ok) groups.push(g);
  }
  const range = async (p: string, start: number, length: number) => {
    const r = await fetch("/disc/" + p, { headers: { Range: `bytes=${start}-${start + length - 1}` } });
    if (r.status !== 206) throw new Error(`${p}: no range (${r.status})`);
    return new Uint8Array(await r.arrayBuffer());
  };
  const movies: string[] = await fetch("/disc-movies").then((r) => r.json()).catch(() => []);
  const movie = (name: string) => new URL("/disc/movies/" + encodeURIComponent(name), location.href).href;
  return { groups, open: (p) => openWith(p, read), range, read, movies, movie };
}

export function pickedDisc(files: FileList): Disc {
  const byPath = new Map<string, File>();
  for (const f of Array.from(files)) {
    const rel = f.webkitRelativePath;
    const i = rel.indexOf("blocks/");
    if (i >= 0) byPath.set(rel.slice(i), f);
    const m = rel.lastIndexOf("movies/");
    if (m >= 0 && /\.bik$/i.test(rel)) byPath.set(rel.slice(m), f);
  }
  const read = async (p: string) => {
    const f = byPath.get(p);
    if (!f) throw new Error(`${p} not in the picked folder`);
    return new Uint8Array(await f.arrayBuffer());
  };
  const range = async (p: string, start: number, length: number) => {
    const f = byPath.get(p);
    if (!f) throw new Error(`${p} not in the picked folder`);
    return new Uint8Array(await f.slice(start, start + length).arrayBuffer());
  };
  const groups = GROUPS.filter((g) => byPath.has(`blocks/${g}/${g.split("/")[1]}.dir`));
  const movies = [...byPath.keys()].filter((k) => k.startsWith("movies/")).map((k) => k.slice(7)).sort();
  const movie = (name: string) => {
    const f = byPath.get("movies/" + name);
    if (!f) throw new Error(`movies/${name} not in the picked folder`);
    return f;
  };
  return { groups, open: (p) => openWith(p, read), range, read, movies, movie };
}

async function openWith(path: string, read: (p: string) => Promise<Uint8Array>): Promise<Group> {
  const base = `blocks/${path}/`;
  const dirBytes = await read(base + path.split("/")[1] + ".dir");
  const pk = new Map<string, Uint8Array>();
  for (const name of parseDir(dirBytes).packages) {
    try { pk.set(name, await read(base + name + ".pkg")); } catch { /* a group may lack one */ }
  }
  return new Group(dirBytes, pk);
}
