"""Print every number the report uses, in report order. Paste the output back to update the .tex.

Usage:  python print_summary.py out/results.json out/loo.json
"""
import json, sys

R = json.load(open(sys.argv[1], encoding="utf-8"))
L = json.load(open(sys.argv[2], encoding="utf-8"))
pct = lambda x: f"{100 * x:.1f}%"

print("== Setup ==")
print(f"M={R['M']}  N={R['N']}  r={R['r']}  played={R['nP']}  candidates={R['nC']}  density={pct(R['density'])}")
print(f"||A||_F={R['fro']:.2f} (sqrt M = {R['M'] ** 0.5:.2f})  sigma_last={R['sigma_last']:.4f}")
for name, h, wt in R["played"]:
    print(f"  played: {name}  {h:.0f} h  w={wt}")
print(f"top-weight game: {R['top_weight_game']}  share raw={pct(R['top_weight_share_raw_hours'])} "
      f"log={pct(R['top_weight_share_log'])}  ratio raw={R['weight_ratio_raw']:.0f}:1 log={R['weight_ratio_log']:.1f}:1")

print("\n== Spectrum ==")
s, en = R["sigma"], R["energy"]
print("sigma_1..6:", [round(x, 2) for x in s[:6]], f" sigma_1 energy share={pct(en[0])}")
print("k for 50/80/90/95%:", R["k_for_50"], R["k_for_80"], R["k_for_90"], R["k_for_95"])
print("energy at k=10/20/50:", pct(en[9]), pct(en[19]), pct(en[49]))

print("\n== Table 1 (Eckart-Young) ==")
for e in R["eckart_young"]:
    print(f"k={e['k']:>3}  E={pct(e['energy'])}  {e['svd_F']:.3f} {e['tail_F']:.3f}  "
          f"{e['svd_2']:.3f} {e['sigma_k1']:.3f}  cols={e['cols_F']:.2f}  rand={e['rand_F']:.2f}")

print("\n== Table 2 (singular vectors) ==")
print(f"v1 >= 0: {R['v1_nonneg']}  u1 >= 0: {R['u1_nonneg']}  cos(v1, mean row)={R['cos_v1_meanrow']:.3f}")
for v in R["vectors"][:5]:
    print(f"d={v['d']} sigma={v['sigma']:.2f}  + {[t for t, _ in v['pos'][:4]]}  - {[t for t, _ in v['neg'][:4]]}")

print("\n== Scores / Figure 2 ==")
print(f"sigma_1 share of E at k=20: {pct(R['v1_share_of_E_k20'])}")
print(f"k=r vs raw cosine max diff: {R['k_r_equals_raw_cosine_maxdiff']:.1e}")
print(f"ov50 >= 90% for all k >= {R['k_from_which_ov50_ge_90']}")
for c in R["comparison"]:
    print(f"{c['config']:<15} ov10={pct(c['ov10']):>6} ov50={pct(c['ov50']):>6} rho={c['spearman']:.2f} "
          f"median={c['median']:.2f} >0.5={pct(c['frac_above_0.5'])} souls-like in top10={c['soulslike_in_top10']}")

print("\n== Table 3 (top 10) ==")
for cfg in ("k=20", "k=r", "k=r, drop v1"):
    c = next(c for c in R["comparison"] if c["config"] == cfg)
    print(cfg)
    for i, (n, sc) in enumerate(c["top10"], 1):
        print(f"  {i:>2}. {n}  {sc / 100:.3f}")

print("\n== Table 4 (leave-one-out) ==")
for cfg, v in L.items():
    print(f"{cfg:<15} trials={v['trials']} candidates={v['n_candidates']} median={v['median']:g} "
          f"in top 50={v['hits50']}/{v['trials']}  ranks={[r for _, r in v['ranks']]}")
print("hidden games:", [n for n, _ in next(iter(L.values()))["ranks"]])

print("\n== Limitation ==")
print(f"FPS-tagged candidates: {R['n_fps_candidates']}")
if "cos_p_cs2_k20" in R:
    print(f"cos(p, CS2) at k=20: {R['cos_p_cs2_k20']:.2f}")
print("best FPS rank by k:", {k: v for k, v in R["best_fps_rank_by_k"].items() if int(k) in (5, 10, 20, 50, 100) or int(k) == R["r"]})
print("best FPS rank over all k >= 10:", min(v for k, v in R["best_fps_rank_by_k"].items() if int(k) >= 10 and v is not None))
