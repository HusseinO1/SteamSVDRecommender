"""Leave-one-out: hide each played game (treat as unowned candidate), report its rank among candidates.
Usage: python3 loo.py games.json profile.json out/loo.json"""
import json
import sys
import numpy as np

catalog = {int(a): v for a, v in json.load(
    open(sys.argv[1])).items() if int(a) != 431960}
profile = {int(a): int(t) for a, t in json.load(open(sys.argv[2])).items()}
SKIP = set()  # app IDs to leave out of the test (none for the report run)
played_all = [a for a, t in profile.items(
) if t >= 30 and a in catalog and a not in SKIP]
print(f"Leave-one-out trials: {len(played_all)}")
configs = {"k=5": slice(0, 5), "k=10": slice(0, 10), "k=20": slice(0, 20), "k=50": slice(0, 50),
           "k=100": slice(0, 100), "k=r": slice(0, None), "k=20, drop v1": slice(1, 20),
           "k=r, drop v1": slice(1, None)}
out = {c: [] for c in configs}
for held in played_all:
    prof = {a: t for a, t in profile.items() if a != held}
    owned = {a for a, t in prof.items() if t > 0}
    played = [(a, t) for a, t in prof.items() if t >= 30 and a in catalog]
    cand = [a for a in sorted(catalog) if a not in owned]
    rows = [catalog[a] for a, _ in played] + [catalog[a] for a in cand]
    w = np.array([np.log(1 + t / 60) for _, t in played])
    nP = len(played)
    tags = sorted({t for r in rows for t in r["tags"]})
    col = {t: j for j, t in enumerate(tags)}
    A = np.zeros((len(rows), len(tags)))
    for i, r in enumerate(rows):
        for t, v in r["tags"].items():
            A[i, col[t]] = v
    A /= np.linalg.norm(A, axis=1, keepdims=True)
    U, s, Vt = np.linalg.svd(A, full_matrices=False)
    h = nP + cand.index(held)
    for c, sl in configs.items():
        E = U[:, sl] * s[sl]
        u = (w[:, None] * E[:nP]).sum(0) / w.sum()
        Ec = E[nP:]
        sc = Ec @ u / (np.linalg.norm(Ec, axis=1) * np.linalg.norm(u))
        rank = int((sc > sc[h - nP]).sum()) + 1
        out[c].append((catalog[held]["name"], rank))
summary = {c: {"trials": len(v), "n_candidates": len(cand), "ranks": v, "median": float(np.median([r for _, r in v])),
               "hits50": sum(r <= 50 for _, r in v)} for c, v in out.items()}
json.dump(summary, open(sys.argv[3], "w"), indent=1)
for c, v in summary.items():
    print(c, v["median"], v["hits50"], [r for _, r in v["ranks"]])
print([n for n, _ in out["k=r"]])
