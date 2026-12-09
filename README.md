# Steam SVD Game Recommender

A desktop app (C++20 / Qt 6 / Eigen) that recommends Steam games using a truncated SVD of the game–tag matrix, plus the NumPy scripts and LaTeX report from my Math 572 final project at UM-Dearborn.

Every Steam game has a player-voted list of tags. Each game becomes a vector of tag weights, and the SVD of the game × tag matrix gives a small set of "genre directions". Unowned games are ranked by cosine similarity to a playtime-weighted average of the games you've played. A 3D "galaxy" view plots every game on singular directions 2–4 and links each top recommendation to the played games that pulled it up.

## Repository layout

```
CMakeLists.txt   Build file for the app
src/             C++/Qt source
analysis/        Python scripts that produce every number and figure in the report
data/            games.json (3,000-game catalog) and profile_report.json (the profile used in the report)
results/         Output of the run used in the report: results.json, loo.json, summary.txt, figures
report/          The project report (PDF)
```

## Building and running the app

Requires Qt 6 (Core, Gui, Widgets, Network) and CMake 3.16+. Eigen 3.4 is used if it's installed; otherwise CMake downloads it.

**Qt Creator:** open `CMakeLists.txt`, pick a Qt 6 kit, and run.

**Command line:**
```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=<path-to-Qt6>
cmake --build build
```

The build copies `data/games.json` next to the executable, so the catalog loads on start-up. In the app, enter your [Steam Web API key](https://steamcommunity.com/dev/apikey) and your 64-bit SteamID, pick *k* and click **Run SVD Recommendation**. Your Steam profile's *Game details* must be set to Public.

On Windows, run `windeployqt` on the built `.exe` if you want to run it outside Qt Creator.

## Reproducing the report

Requires Python 3.10+.

```bash
pip install -r requirements.txt

# Run the analysis on the report's catalog and profile
python analysis/svd_analysis.py data/games.json data/profile_report.json out
python analysis/loo.py data/games.json data/profile_report.json out/loo.json
python analysis/print_summary.py out/results.json out/loo.json > out/summary.txt
```

`out/summary.txt` should match `results/summary.txt`, apart from floating-point round-off in the last digits.

To use your own data instead:

```bash
# Rebuild the catalog from the SteamDB dump (~370 MB, not included):
# download steamdb.min.json from https://github.com/leinstay/steamdb
python analysis/build_catalog.py steamdb.min.json data/games.json

# Download a Steam profile
python analysis/fetch_profile.py <API_KEY> <STEAMID64> profile.json
```

## App vs. analysis scripts

Both use the same matrix, weights and scoring, and give identical recommendations for catalog games. One difference: if a played game isn't in the catalog, the app fetches its tags from SteamSpy and includes it, while the scripts (and the report) skip it. So for libraries with many games outside the catalog, the app's results can differ from the scripts'.

## Data sources

- Game tags and review counts: [leinstay/steamdb](https://github.com/leinstay/steamdb)
- Player libraries and playtimes: [Steam Web API](https://steamcommunity.com/dev) (`IPlayerService/GetOwnedGames`)
- Fallback tags for games outside the catalog (app only): [SteamSpy](https://steamspy.com/api.php)

## Report

[`report/572Proj_3.pdf`](report/572Proj_3.pdf): *Low-Rank Structure in Steam's Game-Tag Matrix: A Truncated-SVD Recommender* (Math 572: Introduction to Computational Mathematics).
