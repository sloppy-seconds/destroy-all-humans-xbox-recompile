# web/render

A three.js viewer (three 0.187.0, pinned) for what `web/assets` decodes: a level's
terrain at its placement entries, its meshes (textured by the material rules) and
terrain pieces one at a time, its textures. Reads the player's own disc; holds no
game data.

```
npm install
DAH_DISC=../../game_files npm run dev     # serves the disc at /disc/ for the page
npm run dev                               # or pick the folder in the page
```

Not shown yet: game objects (the scripts spawn them: next, the headless engine's state
from `web/headless` driving what is drawn), `instances`, terrain textures, skinned
characters. Grey draw groups have no texture link found. See `docs/formats/assets.md`.
