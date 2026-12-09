"""Build games.json (the catalog) from the SteamDB dump.

Usage:  python build_catalog.py steamdb.min.json games.json

Matches the report: the 3,000 most-reviewed games with >= 500 reviews, user tags only,
at most 20 tags per game, tag at position l (0 = most votes) gets weight L - l.
Wallpaper Engine (431960) is KEPT here on purpose: svd_analysis.py and loo.py drop it,
so the analysis sees 3,000 - 1 = 2,999 games, as the report says.
"""
import json, sys

src, dst = sys.argv[1], sys.argv[2]
with open(src, "r", encoding="utf-8") as f:
    raw = json.load(f)
if isinstance(raw, dict):
    raw = list(raw.values())
print(f"Rows in dump: {len(raw)}")
print("Fields of first row:", list(raw[0].keys()))


def first(g, *keys):
    for k in keys:
        if g.get(k) not in (None, "", [], {}):
            return g[k]
    return None


def to_int(x):
    try:
        return int(str(x).replace(",", ""))
    except (TypeError, ValueError):
        return 0


def tag_list(tags):
    """Return tags in vote order (most votes first)."""
    if isinstance(tags, list):
        return [str(t).strip() for t in tags if str(t).strip()]
    if isinstance(tags, dict):  # {tag: votes} -> sort by votes
        return [t for t, _ in sorted(tags.items(), key=lambda kv: -float(kv[1]))]
    if isinstance(tags, str):   # "Action,RPG,Souls-like"
        return [t.strip() for t in tags.split(",") if t.strip()]
    return []


games, skipped_no_tags = [], 0
for g in raw:
    app_id = to_int(first(g, "steam_appid", "sid", "appid"))
    name = first(g, "name")
    reviews = to_int(first(g, "steam_reviews_count", "reviews", "total_reviews"))
    tags = tag_list(first(g, "tags"))[:20]          # user tags only, no genres
    if not app_id or not name or reviews < 500:
        continue
    if not tags:
        skipped_no_tags += 1
        continue
    games.append((reviews, app_id, name, tags))

games.sort(key=lambda x: -x[0])
top = games[:3000]

catalog = {}
for _, app_id, name, tags in top:
    L = len(tags)
    catalog[str(app_id)] = {"name": name, "tags": {t: float(L - l) for l, t in enumerate(tags)}}

with open(dst, "w", encoding="utf-8") as f:
    json.dump(catalog, f, indent=1)

print(f"Games with >= 500 reviews and tags: {len(games)}  (skipped for missing tags: {skipped_no_tags})")
print(f"Saved {len(catalog)} games to {dst}")
print("Wallpaper Engine (431960) in catalog:", "431960" in catalog, "(should be True)")
print("Counter-Strike 2 (730) in catalog:", "730" in catalog)
print("Fewest reviews kept:", top[-1][0], "| max tags per game:", max(len(t) for *_, t in top))
