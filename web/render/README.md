# web/render

A three.js viewer (three 0.187.0, pinned) for what `web/assets` decodes: a group's
meshes and terrain pieces one at a time, its textures, and the world record's
placement entries. Reads the player's own disc; holds no game data.

```
npm install
DAH_DISC=../../game_files npm run dev     # serves the disc at /disc/ for the page
npm run dev                               # or pick the folder in the page
```

Not shown yet, because not decoded: where things are placed, which material each draw
group uses (groups are shaded by material index), skinned characters. See
`docs/formats/assets.md`. Next: placement and materials, then the headless engine's
state (`web/headless`) driving what is drawn.
