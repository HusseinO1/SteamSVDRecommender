"""Download a player's library + playtimes from the Steam Web API.

Usage:  python fetch_profile.py API_KEY STEAMID64 profile.json
Needs 'Game details' set to Public in the account's Steam privacy settings.
"""
import json, sys, urllib.request

key, sid, out = sys.argv[1], sys.argv[2], sys.argv[3]
url = ("https://api.steampowered.com/IPlayerService/GetOwnedGames/v1/"
       f"?key={key}&steamid={sid}&include_appinfo=1&include_played_free_games=1&format=json")
games = json.load(urllib.request.urlopen(url))["response"].get("games", [])
if not games:
    sys.exit("No games returned. Check that 'Game details' is set to Public.")
with open(out, "w", encoding="utf-8") as f:
    json.dump({str(g["appid"]): g["playtime_forever"] for g in games}, f, indent=1)
print(f"{len(games)} games written to {out}")
for g in sorted(games, key=lambda g: -g["playtime_forever"])[:15]:
    print(f"  {g['playtime_forever'] / 60:7.1f} h  {g.get('name', g['appid'])}")
