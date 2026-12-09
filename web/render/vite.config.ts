// Dev server. With DAH_DISC=<folder holding blocks/> (e.g. ../../game_files) the
// player's disc is served at /disc/ for the page to read; nothing is copied. Without
// it, the page asks the player to pick the folder.
import { defineConfig, type Plugin } from "vite";
import { createReadStream, existsSync, statSync } from "node:fs";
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
        createReadStream(f).pipe(res);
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
