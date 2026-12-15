// Dev server. With DAH_DISC=<folder holding blocks/> (e.g. ../../game_files) the
// player's disc is served at /disc/ for the page to read; nothing is copied. Without
// it, the page asks the player to pick the folder.
import { defineConfig, type Plugin } from "vite";
import { createReadStream, existsSync, statSync, readdirSync } from "node:fs";
import { resolve, join, normalize } from "node:path";

function disc(): Plugin {
  const root = process.env.DAH_DISC ? resolve(process.env.DAH_DISC) : null;
  return {
    name: "dah-disc",
    configureServer(server) {
      server.middlewares.use("/disc/", (req, res, next) => {
        if (!root) { res.statusCode = 404; res.end(); return; }
        const rel = normalize(decodeURIComponent((req.url ?? "/").split("?")[0])).replace(/^([/\\])+/, "");
        const f = join(root, rel);
        if (!f.startsWith(root) || !existsSync(f) || !statSync(f).isFile()) return next();
        res.setHeader("Content-Type", "application/octet-stream");
        res.setHeader("Accept-Ranges", "bytes");
        // one byte range (the audio's streamed sounds are read a block at a time)
        const m = /^bytes=(\d+)-(\d+)$/.exec(req.headers.range ?? "");
        const size = statSync(f).size;
        if (m && +m[1] <= +m[2] && +m[1] < size) {
          const start = +m[1], end = Math.min(+m[2], size - 1);
          res.statusCode = 206;
          res.setHeader("Content-Range", `bytes ${start}-${end}/${size}`);
          res.setHeader("Content-Length", String(end - start + 1));
          createReadStream(f, { start, end }).pipe(res);
          return;
        }
        createReadStream(f).pipe(res);
      });
      // the extracted scripts (game_files/scripts, tools/lua_decompile.sh), listed for
      // the headless engine in the page; the chunks themselves are under /disc/scripts/
      server.middlewares.use("/disc-scripts", (_req, res) => {
        const dir = root && join(root, "scripts");
        const out: string[] = [];
        const walk = (d: string, rel: string) => {
          for (const e of readdirSync(d, { withFileTypes: true })) {
            if (e.isDirectory()) walk(join(d, e.name), rel + e.name + "/");
            else if (e.name.toLowerCase().endsWith(".luac")) out.push(rel + e.name);
          }
        };
        if (dir && existsSync(dir)) walk(dir, "");
        res.setHeader("Content-Type", "application/json");
        res.end(JSON.stringify(out));
      });
      // recorded live sessions (tools/record_session.sh): DAH_SESSION/<name>/... ,
      // serving timeline.json and shots/shotN.png to the ?session= page mode
      const sroot = resolve(process.env.DAH_SESSION ?? "/var/tmp/dah-rec");
      server.middlewares.use("/session/", (req, res) => {
        const rel = normalize(decodeURIComponent((req.url ?? "/").split("?")[0])).replace(/^([/\\])+/, "");
        const f = join(sroot, rel);
        if (!f.startsWith(sroot) || !existsSync(f) || !statSync(f).isFile()) { res.statusCode = 404; res.end("no session file"); return; }
        res.setHeader("Content-Type", rel.endsWith(".json") ? "application/json" : rel.endsWith(".png") ? "image/png" : "application/octet-stream");
        createReadStream(f).pipe(res);
      });
      // the Lua 4.0 VM built to wasm (tools/build_lua4_wasm.sh)
      const wasm = resolve(import.meta.dirname, "../../build/lua4wasm");
      server.middlewares.use("/lua4wasm/", (req, res, next) => {
        const name = (req.url ?? "").split("?")[0].replace(/^\/+/, "");
        const f = join(wasm, name);
        if (!/^lua4\.(mjs|wasm)$/.test(name) || !existsSync(f)) return next();
        res.setHeader("Content-Type", name.endsWith(".wasm") ? "application/wasm" : "text/javascript");
        createReadStream(f).pipe(res);
      });
      // the Bink movies (movies/*.bik), by name, for the movie player
      server.middlewares.use("/disc-movies", (_req, res) => {
        const dir = root && join(root, "movies");
        const out = dir && existsSync(dir) ? readdirSync(dir).filter((n) => /\.bik$/i.test(n)).sort() : [];
        res.setHeader("Content-Type", "application/json");
        res.end(JSON.stringify(out));
      });
      server.middlewares.use("/disc-config", (_req, res) => {
        res.setHeader("Content-Type", "application/json");
        res.end(JSON.stringify({ served: !!root }));
      });
    },
  };
}

export default defineConfig({
  plugins: [disc()],
  server: { fs: { allow: [resolve(import.meta.dirname, "..")] } },
});
