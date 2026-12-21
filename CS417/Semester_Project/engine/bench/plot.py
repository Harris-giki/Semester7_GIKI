"""CSV -> figures/*.png and results/tables.md.

Run from engine/:  uv run --no-project --with matplotlib python bench/plot.py
"""
import csv
import os
from collections import defaultdict

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

ROOT = os.path.join(os.path.dirname(__file__), "..", "..")
RES = os.path.join(ROOT, "results")
FIG = os.path.join(ROOT, "figures")
os.makedirs(FIG, exist_ok=True)
plt.rcParams.update({"figure.dpi": 140, "font.size": 9, "axes.grid": True, "grid.alpha": 0.3})


def load(name):
    path = os.path.join(RES, f"summary_{name}.csv")
    if not os.path.exists(path):
        return []
    with open(path) as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        for k in ("threads", "reps", "cells"):
            r[k] = int(r[k])
        for k in ("median_s", "median_setup_s", "median_prop_s", "min_s", "max_s", "speedup", "efficiency", "imbalance"):
            r[k] = float(r[k])
        for k in ("messages", "rounds", "expanded"):
            r[k] = int(r[k])
    return rows


def save(fig, name):
    fig.tight_layout()
    fig.savefig(os.path.join(FIG, name))
    plt.close(fig)
    print("wrote", name)


md = ["# Measured results\n", "All times are medians of 5 timed runs after 1 warm-up. Speedup = median serial / median parallel.\n"]


def table(title, rows, cols):
    md.append(f"\n## {title}\n")
    md.append("| " + " | ".join(c[0] for c in cols) + " |")
    md.append("|" + "---|" * len(cols))
    for r in rows:
        md.append("| " + " | ".join(c[1](r) for c in cols) + " |")


ms = lambda k: (lambda r: f"{r[k] * 1e3:.2f}")  # noqa: E731
COLS = [("world", lambda r: r["world"]), ("impl", lambda r: {"serial": "serial", "omp": "A (OpenMP)", "pt": "B (pthreads)"}[r["impl"]]),
        ("threads", lambda r: str(r["threads"])), ("variant", lambda r: r["variant"]), ("median ms", ms("median_s")),
        ("setup ms", ms("median_setup_s")), ("flood ms", ms("median_prop_s")), ("min-max ms", lambda r: f"{r['min_s']*1e3:.2f}-{r['max_s']*1e3:.2f}"),
        ("speedup", lambda r: f"{r['speedup']:.2f}x"), ("eff.", lambda r: f"{r['efficiency']*100:.0f}%"),
        ("messages", lambda r: f"{r['messages']:,}"), ("rounds", lambda r: str(r["rounds"])), ("imbalance", lambda r: f"{r['imbalance']:.2f}")]

# ---- E1: main speedup curves
e1 = load("E1")
if e1:
    table("E1: lighting, two sizes x threads (serial vs design A vs design B)", e1, COLS)
    fig, axes = plt.subplots(1, 2, figsize=(9, 3.4), sharey=True)
    for ax, world in zip(axes, sorted({r["world"] for r in e1}, key=lambda w: int(w.split("x")[0]))):
        for impl, label, m in (("omp", "A: OpenMP shared frontier", "o-"), ("pt", "B: pthreads owned chunks", "s-")):
            rr = sorted([r for r in e1 if r["world"] == world and r["impl"] == impl], key=lambda r: r["threads"])
            ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], m, label=label)
        ax.axhline(1, color="k", lw=0.6)
        ax.axvline(4.5, color="gray", ls=":", lw=1)
        ax.text(4.7, 0.04, "E-cores join ->", color="gray", fontsize=7, transform=ax.get_xaxis_transform())
        cells = next(r["cells"] for r in e1 if r["world"] == world)
        ax.set_title(f"{world} ({cells / 1e6:.1f}M cells)")
        ax.set_xlabel("threads")
        ax.set_xticks([1, 2, 4, 8, 10])
    axes[0].set_ylabel("speedup vs serial")
    axes[0].legend(fontsize=7)
    save(fig, "e1_speedup.png")

    big = sorted([r for r in e1 if r["world"].startswith("512")], key=lambda r: (r["impl"] != "serial", r["impl"], r["threads"]))
    fig, ax = plt.subplots(figsize=(7.5, 3.2))
    labels = [("serial" if r["impl"] == "serial" else f"{'A' if r['impl'] == 'omp' else 'B'} T={r['threads']}") for r in big]
    su = [r["median_setup_s"] * 1e3 for r in big]
    pr = [r["median_prop_s"] * 1e3 for r in big]
    ax.bar(labels, su, label="setup: zero + sky columns + seeding (streaming)")
    ax.bar(labels, pr, bottom=su, label="flood: bucketed BFS (irregular)")
    ax.set_ylabel("ms (median)")
    ax.set_title("E1 time breakdown, 512x256x512")
    ax.legend(fontsize=7)
    plt.setp(ax.get_xticklabels(), rotation=45, ha="right")
    save(fig, "e1_breakdown.png")

# ---- E2: chunk size x assignment
e2 = load("E2")
if e2:
    table("E2: design B chunk size x assignment (512x128x512)", e2, COLS)
    fig, (a1, a2) = plt.subplots(1, 2, figsize=(9, 3.3))
    for assign, m in (("slab", "o-"), ("cyclic", "s-")):
        for t, ls in ((4, "--"), (8, "-")):
            rr = sorted([r for r in e2 if r["variant"].startswith(assign) and r["threads"] == t], key=lambda r: int(r["variant"].split("C")[1]))
            cs = [int(r["variant"].split("C")[1]) for r in rr]
            a1.plot(cs, [r["speedup"] for r in rr], marker=m[0], ls=ls, label=f"{assign} T={t}")
            if t == 8:
                a2.plot(cs, [r["messages"] / 1e3 for r in rr], m, label=f"{assign}: messages (k)")
                a2.plot(cs, [r["imbalance"] * 100 for r in rr], marker=m[0], ls=":", label=f"{assign}: imbalance x100")
    for a in (a1, a2):
        a.set_xscale("log", base=2)
        a.set_xticks([4, 8, 16, 32, 64])
        a.set_xticklabels(["4", "8", "16", "32", "64"])
        a.set_xlabel("chunk edge C (columns)")
    a1.set_ylabel("speedup")
    a1.set_title("speedup")
    a1.legend(fontsize=7)
    a2.set_title("T=8: communication vs load balance")
    a2.legend(fontsize=7)
    save(fig, "e2_chunks.png")

# ---- E3: schedule
e3 = load("E3")
if e3:
    table("E3: design A static vs dynamic frontier schedule (512x128x512)", e3, COLS)
    fig, ax = plt.subplots(figsize=(4.5, 3))
    for v, m in (("static", "o-"), ("dynamic", "s-")):
        rr = sorted([r for r in e3 if r["variant"] == v], key=lambda r: r["threads"])
        ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], m, label=v)
    ax.set_xlabel("threads")
    ax.set_ylabel("speedup")
    ax.set_title("E3: OpenMP schedule of the frontier")
    ax.legend()
    save(fig, "e3_schedule.png")

# ---- E4: PDCRemainder-737
e4 = load("E4")
if e4:
    table("E4: PDCRemainder-737 uneven partition (737x64x737)", e4, COLS)
    fig, ax = plt.subplots(figsize=(5, 3))
    for (impl, v), m in ((("omp", "static"), "o-"), (("pt", "slab/C16"), "s-"), (("pt", "cyclic/C16"), "^-")):
        rr = sorted([r for r in e4 if r["impl"] == impl and r["variant"] == v], key=lambda r: r["threads"])
        ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], m, label=f"{'A' if impl == 'omp' else 'B'} {v}")
    ax.set_xlabel("threads")
    ax.set_ylabel("speedup")
    ax.set_title("E4: PDCRemainder-737 (737 = 46x16 + 1)")
    ax.legend(fontsize=7)
    save(fig, "e4_remainder737.png")

# ---- E5: clustering
e5 = load("E5a") + load("E5b")
if e5:
    for r in load("E5a"):
        r["world"] += " clustered"
    rows = [dict(r, world=r["world"] + " (clustered)") for r in load("E5a")] + [dict(r, world=r["world"] + " (uniform)") for r in load("E5b")]
    table("E5: light sources clustered vs uniform (design B, T=8, C16)", rows, COLS)

# ---- E6: explosions
e6 = load("E6a") + load("E6b")
if e6:
    rows = [dict(r, world="TNT 16^3") for r in load("E6a")] + [dict(r, world="TNT 24^3") for r in load("E6b")]
    table("E6: explosions (serial vs OpenMP), 256x96x256", rows, COLS[:5] + [COLS[8], COLS[9]])
    fig, ax = plt.subplots(figsize=(5, 3.2))
    for name, rr0, m in (("explosions, TNT 16^3", load("E6a"), "o-"), ("explosions, TNT 24^3", load("E6b"), "s-")):
        rr = sorted([r for r in rr0 if r["impl"] == "omp"], key=lambda r: r["threads"])
        ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], m, label=name)
    if e1:
        rr = sorted([r for r in e1 if r["world"].startswith("512") and r["impl"] == "omp"], key=lambda r: r["threads"])
        ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], "x--", label="lighting A, 512x256x512")
    ax.plot([1, 4, 10], [1, 4, 4 + 6 * 0.35], ":", color="gray", label="core-weighted ideal (4P + 6E)")
    ax.set_xlabel("threads")
    ax.set_ylabel("speedup")
    ax.set_title("compute-bound vs memory-bound kernel")
    ax.legend(fontsize=7)
    save(fig, "e6_explosions.png")

# ---- E7: bandwidth
e7 = load("E7")
if e7:
    md.append("\n## E7: memory bandwidth (512 MB buffer)\n\n| threads | write GB/s | read GB/s |\n|---|---|---|")
    for r in sorted(e7, key=lambda r: r["threads"]):
        md.append(f"| {r['threads']} | {r['speedup']:.1f} | {r['efficiency']:.1f} |")
    fig, ax = plt.subplots(figsize=(4.5, 3))
    rr = sorted(e7, key=lambda r: r["threads"])
    ax.plot([r["threads"] for r in rr], [r["efficiency"] for r in rr], "o-", label="read")
    ax.plot([r["threads"] for r in rr], [r["speedup"] for r in rr], "s-", label="write (memset)")
    ax.set_xlabel("threads")
    ax.set_ylabel("GB/s")
    ax.set_title("E7: bandwidth ceiling")
    ax.legend()
    save(fig, "e7_bandwidth.png")

with open(os.path.join(RES, "tables.md"), "w") as f:
    f.write("\n".join(md) + "\n")
print("wrote results/tables.md")
