# web/render

A three.js viewer (three 0.187.0, pinned) for what `web/assets` decodes: a level's
textured terrain, instance sets (fences, ground cover) and its objects where the game
places them (trees, rocks, vehicles assembled from their parts, characters and
animals playing their clips), its meshes and terrain pieces one at a time, its textures. `?cam=ex,ey,ez,
tx,ty,tz` sets the camera in game coordinates, `?t=` freezes the animation clock,
`?clip=` offsets which clip each skin plays. Reads the player's own disc; holds no
game data.

```
npm install
DAH_DISC=../../game_files npm run dev     # serves the disc at /disc/ for the page
npm run dev                               # or pick the folder in the page
```

Not shown yet: game objects (buildings, trees, fences, actors: where the engine places
them is not decoded), skinned characters. See `docs/formats/assets.md`.
