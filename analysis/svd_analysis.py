"""
Reproduces the Steam SVD recommender's math (SteamRecommender::computeSVD) in NumPy
and produces every number and figure used in the final report.

One difference from the app: the app also pulls tags from SteamSpy for played games that
are missing from the catalog. This script (like the report) only uses catalog games.

Usage:  python3 svd_analysis.py games.json profile.json outdir
profile.json: {"<appid>": playtime_minutes, ...}  (same field as Steam's playtime_forever)
"""
import json, sys, os
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

games_path, profile_path, out = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(out, exist_ok=True)
catalog = {int(a): v for a, v in json.load(open(games_path)).items() if int(a) != 431960}
profile = {int(a): int(t) for a, t in json.load(open(profile_path)).items()}

# ---- played set P and candidate set C (as in the C++ code, catalog games only) ----
owned = {a for a, t in profile.items() if t > 0}
played = [(a, t) for a, t in profile.items() if t >= 30 and a in catalog]
rows = [catalog[a] for a, _ in played]
w = np.array([np.log(1.0 + t / 60.0) for _, t in played])
cand_ids = [a for a in sorted(catalog) if a not in owned]
rows += [catalog[a] for a in cand_ids]
nP = len(played)
P = np.arange(nP); C = np.arange(nP, len(rows))

tags = sorted({t for r in rows for t in r["tags"]})
col = {t: j for j, t in enumerate(tags)}
M, N = len(rows), len(tags)
A = np.zeros((M, N))
for i, r in enumerate(rows):
    for t, v in r["tags"].items():
        A[i, col[t]] = v
A /= np.linalg.norm(A, axis=1, keepdims=True)

U, s, Vt = np.linalg.svd(A, full_matrices=False)   # LAPACK gesdd = divide & conquer
r = len(s)
energy = np.cumsum(s**2) / np.sum(s**2)
R = {"M": M, "N": N, "r": r, "nP": nP, "nC": len(C),
     "density": float((A > 0).mean()), "fro2": float(np.sum(A**2)),
     "sigma": s.tolist(), "energy": energy.tolist()}
for q in (0.5, 0.7, 0.8, 0.9, 0.95, 0.99):
    R[f"k_for_{int(q*100)}"] = int(np.searchsorted(energy, q) + 1)

# ---- Eckart-Young check: SVD truncation vs two other rank-k approximations ----
rng = np.random.default_rng(0)
freq_order = np.argsort(-(A > 0).sum(0))
ey = []
for k in (5, 10, 20, 50, 100):
    Ak = (U[:, :k] * s[:k]) @ Vt[:k]
    # (a) keep only the k most common tag columns (rank <= k)
    B1 = np.zeros_like(A); B1[:, freq_order[:k]] = A[:, freq_order[:k]]
    # (b) orthogonal projection of rows onto a random k-dim subspace of R^N
    Q, _ = np.linalg.qr(rng.standard_normal((N, k))); B2 = A @ Q @ Q.T
    ey.append({"k": k,
               "svd_F": float(np.linalg.norm(A - Ak)), "tail_F": float(np.sqrt(np.sum(s[k:]**2))),
               "svd_2": float(np.linalg.norm(A - Ak, 2)), "sigma_k1": float(s[k]),
               "cols_F": float(np.linalg.norm(A - B1)), "rand_F": float(np.linalg.norm(A - B2)),
               "energy": float(energy[k-1])})
R["eckart_young"] = ey

# ---- singular vectors: sign-fix so v1 >= 0, list top tags ----
sign = np.sign(Vt.sum(1)); sign[sign == 0] = 1
U *= sign; Vt *= sign[:, None]
R["v1_nonneg"] = bool((Vt[0] >= -1e-12).all()); R["u1_nonneg"] = bool((U[:, 0] >= -1e-12).all())
mean_row = A.mean(0)
R["cos_v1_meanrow"] = float(Vt[0] @ mean_row / np.linalg.norm(mean_row))
R["frac_tags_v1_pos"] = float((Vt[0] > 1e-12).mean())
vecs = []
for d in range(6):
    v = Vt[d]; o = np.argsort(v)
    vecs.append({"d": d + 1, "sigma": float(s[d]),
                 "pos": [(tags[j], round(float(v[j]), 3)) for j in o[::-1][:6]],
                 "neg": [(tags[j], round(float(v[j]), 3)) for j in o[:6]]})
R["vectors"] = vecs

# ---- recommendation engine for a given set of latent dims ----
def scores(dims):
    E = U[:, dims] * s[dims]
    u = (w[:, None] * E[P]).sum(0) / w.sum()
    Ec = E[C]
    return Ec @ u / (np.linalg.norm(Ec, axis=1) * np.linalg.norm(u) + 1e-300)

def rank_of(sc): return np.argsort(-sc, kind="stable")
name = lambda ci: rows[C[0] + ci]["name"]
configs = {f"k={k}": np.arange(k) for k in (2, 3, 5, 10, 20, 50, 100)}
configs["k=r"] = np.arange(r)
configs["k=20, drop v1"] = np.arange(1, 20)
configs["k=r, drop v1"] = np.arange(1, r)
S = {c: scores(d) for c, d in configs.items()}

# sanity: k = r equals plain cosine on the raw tag rows of A
u_raw = (w[:, None] * A[P]).sum(0) / w.sum()
raw = A[C] @ u_raw / (np.linalg.norm(A[C], axis=1) * np.linalg.norm(u_raw))
R["k_r_equals_raw_cosine_maxdiff"] = float(np.max(np.abs(raw - S["k=r"])))

ref = rank_of(S["k=r"])
def overlap(a, b, n): return len(set(a[:n]) & set(b[:n])) / n
def spearman(x, y):
    rx = np.argsort(np.argsort(-x)); ry = np.argsort(np.argsort(-y))
    return float(np.corrcoef(rx, ry)[0, 1])
cmp = []
for c, sc in S.items():
    rk = rank_of(sc)
    cmp.append({"config": c, "ov10": overlap(rk, ref, 10), "ov50": overlap(rk, ref, 50),
                "spearman": spearman(sc, S["k=r"]),
                "min": float(sc.min()), "median": float(np.median(sc)), "p99": float(np.percentile(sc, 99)),
                "max": float(sc.max()), "frac_above_0.5": float((sc > 0.5).mean()),
                "top10": [(name(i), round(float(sc[i]) * 100, 1)) for i in rk[:10]]})
R["comparison"] = cmp

# overlap@50 with k=r as a function of k (for the plot)
ks = list(range(2, 101)) + [150, 200, 300, r]
ks = sorted(set(k for k in ks if k <= r))
R["ov_curve"] = [(k, overlap(rank_of(scores(np.arange(k))), ref, 50),
                  overlap(rank_of(scores(np.arange(k))), ref, 10)) for k in ks]

# share of ||e_i||^2 carried by coordinate 1 at k = 20
E20 = U[:, :20] * s[:20]
R["v1_share_k20_median"] = float(np.median(E20[:, 0]**2 / (E20**2).sum(1)))
R["played"] = [(rows[i]["name"], profile[a] / 60, round(float(w[i]), 2)) for i, (a, _) in enumerate(played)]

# ---- extra numbers quoted in the report text ----
R["fro"] = float(np.sqrt(R["fro2"]))
R["sigma_last"] = float(s[-1])
R["v1_share_of_E_k20"] = float(s[0]**2 / np.sum(s[:20]**2))      # sigma_1^2 / sum_{i<=20} sigma_i^2
hours = np.array([t / 60 for _, t in played])
R["top_weight_game"] = rows[int(np.argmax(w))]["name"]
R["top_weight_share_raw_hours"] = float(hours.max() / hours.sum())
R["top_weight_share_log"] = float(w.max() / w.sum())
R["weight_ratio_raw"] = float(hours.max() / hours.min()); R["weight_ratio_log"] = float(w.max() / w.min())
soulslike = np.array(["Souls-like" in rows[C[0] + i]["tags"] for i in range(len(C))])
fps = np.array(["FPS" in rows[C[0] + i]["tags"] for i in range(len(C))])
R["n_fps_candidates"] = int(fps.sum())
for c in cmp:
    c["soulslike_in_top10"] = int(soulslike[rank_of(S[c["config"]])[:10]].sum())
best_fps = {}
for k in ks:
    rk = rank_of(scores(np.arange(k)))
    pos = np.empty(len(rk), int); pos[rk] = np.arange(1, len(rk) + 1)
    best_fps[k] = int(pos[fps].min()) if fps.any() else None
R["best_fps_rank_by_k"] = best_fps
ov = R["ov_curve"]
R["k_from_which_ov50_ge_90"] = next((ov[i][0] for i in range(len(ov)) if all(o >= 0.9 for _, o, _ in ov[i:])), None)
cs2 = [i for i, (a, _) in enumerate(played) if a == 730]
if cs2:
    E20 = U[:, :20] * s[:20]; u20 = (w[:, None] * E20[P]).sum(0) / w.sum(); e = E20[cs2[0]]
    R["cos_p_cs2_k20"] = float(u20 @ e / (np.linalg.norm(u20) * np.linalg.norm(e)))
json.dump(R, open(os.path.join(out, "results.json"), "w"), indent=1)

# ---------------- figures ----------------
BLUE, ORANGE, AQUA, INK, INK2 = "#257de0", "#f47230", "#00b894", "#191919", "#666666"
plt.rcParams.update({"font.size": 9, "axes.edgecolor": INK2, "axes.labelcolor": INK,
                     "xtick.color": INK2, "ytick.color": INK2, "axes.spines.top": False,
                     "axes.spines.right": False, "axes.grid": True, "grid.color": "#e6e6e6",
                     "grid.linewidth": 0.6, "font.family": "serif"})

fig, (a1, a2) = plt.subplots(1, 2, figsize=(6.6, 2.5))
idx = np.arange(1, r + 1)
a1.semilogy(idx, s, color=BLUE, lw=1.5)
a1.set_xlabel("index $i$"); a1.set_ylabel(r"$\sigma_i$ (log scale)")
a1.annotate(rf"$\sigma_1={s[0]:.1f}$", (1, s[0]), (40, s[0] * 0.8), fontsize=8, color=INK,
            arrowprops=dict(arrowstyle="-", color=INK2, lw=0.6))
a1.set_title("Singular value spectrum", fontsize=9, color=INK)
a2.plot(idx, energy * 100, color=BLUE, lw=1.5)
for k in (10, 20, 50):
    a2.plot([k], [energy[k-1] * 100], "o", ms=4, color=BLUE, mec="white", mew=1)
    a2.annotate(f"$k={k}$: {energy[k-1]*100:.0f}%", (k, energy[k-1] * 100),
                (180, {10: 22, 20: 38, 50: 54}[k]), fontsize=8, color=INK,
                arrowprops=dict(arrowstyle="-", color=INK2, lw=0.6))
a2.set_xlabel("$k$"); a2.set_ylabel("energy retained (%)"); a2.set_ylim(0, 102)
a2.set_title(r"$\sum_{i\leq k}\sigma_i^2 / \|A\|_F^2$", fontsize=9, color=INK)
fig.tight_layout(); fig.savefig(os.path.join(out, "fig_spectrum.pdf")); plt.close(fig)

fig, ax = plt.subplots(figsize=(6.6, 2.4))
bins = np.linspace(-0.65, 1.0, 67)
for c, colr in (("k=20", BLUE), ("k=20, drop v1", ORANGE), ("k=r", AQUA)):
    ax.hist(S[c], bins=bins, histtype="step", lw=1.5, color=colr, label=c.replace("v1", r"$\mathbf{v}_1$"))
ax.set_xlabel(r"cosine score $S(\mathbf{p}, c)$ over all candidate games"); ax.set_ylabel("games")
ax.legend(frameon=False, fontsize=8, loc="upper left")
fig.tight_layout(); fig.savefig(os.path.join(out, "fig_scores.pdf")); plt.close(fig)

fig, ax = plt.subplots(figsize=(6.6, 2.3))
kk = [k for k, _, _ in R["ov_curve"]]
ax.plot(kk, [o * 100 for _, o, _ in R["ov_curve"]], color=BLUE, lw=1.5, label="top-50 overlap")
ax.plot(kk, [o * 100 for _, _, o in R["ov_curve"]], color=ORANGE, lw=1.5, label="top-10 overlap")
ax.set_xscale("log"); ax.set_xlabel("$k$ (log scale)"); ax.set_ylabel(r"% shared with $k=r$")
ax.set_ylim(0, 102); ax.legend(frameon=False, fontsize=8, loc="lower right")
fig.tight_layout(); fig.savefig(os.path.join(out, "fig_overlap.pdf")); plt.close(fig)
print("done")

# combined two-panel figure used in the final report
fig, (a1, a2) = plt.subplots(1, 2, figsize=(6.6, 2.45))
bins = np.linspace(-0.65, 1.0, 56)
for c, colr, lab in (("k=20", BLUE, "$k=20$"), ("k=20, drop v1", ORANGE, r"$k=20$, drop $\mathbf{v}_1$"), ("k=r", AQUA, "$k=r$")):
    a1.hist(S[c], bins=bins, histtype="step", lw=1.4, color=colr, label=lab)
a1.set_xlabel(r"score $S(\mathbf{p}, c)$, all candidates"); a1.set_ylabel("games")
a1.legend(frameon=False, fontsize=7.5, loc="upper left")
a1.set_title("Score distribution", fontsize=9, color=INK)
a2.plot(kk, [o * 100 for _, o, _ in R["ov_curve"]], color=BLUE, lw=1.5, label="top-50")
a2.plot(kk, [o * 100 for _, _, o in R["ov_curve"]], color=ORANGE, lw=1.5, label="top-10")
a2.set_xscale("log"); a2.set_xlabel("$k$ (log scale)"); a2.set_ylabel(r"% shared with $k=r$")
a2.set_ylim(0, 102); a2.legend(frameon=False, fontsize=7.5, loc="lower right")
a2.set_title("Agreement with the untruncated ranking", fontsize=9, color=INK)
fig.tight_layout(); fig.savefig(os.path.join(out, "fig_scores_overlap.pdf")); plt.close(fig)
