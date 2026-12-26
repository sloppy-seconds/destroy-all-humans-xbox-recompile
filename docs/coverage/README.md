# Coverage dashboard

This directory contains the static UI for the routine-coverage report. It is an
original take on the reference project's coverage map: tile area is function
size, with filters and grouping by library, state, or 64 KiB address region.

Generate a local site with the project virtualenv:

```sh
.venv/bin/python tools/coverage_dashboard.py --out build/coverage
```

Open `build/coverage/index.html`. The output is self-contained and includes a
`.nojekyll` file for GitHub Pages.

The generator intentionally uses only tracked inputs:

- `src/recomp/gen/` for the lifted function inventory;
- `src/readable/manifest.json` for readable/verification state and evidence;
- `game_files/dah_analysis.json` for XBE section ranges;
- `analysis/ghidra_names_xbe.json` for recovered names.

It does **not** read `game_files/default.xbe`, local logs, `references/`, or
dev-build name tables. Thus the same command can run in GitHub Actions without
the player's disc or private local evidence. The manifest remains the authority
for verification state; a negative-control run is shown as supporting detail,
not as a replacement for a successful verification.

`.github/workflows/coverage.yml` generates this site on pushes to `main` and on
manual workflow dispatch, then deploys it using GitHub Pages. Repository
Settings → Pages → Build and deployment must be set to **GitHub Actions**.
