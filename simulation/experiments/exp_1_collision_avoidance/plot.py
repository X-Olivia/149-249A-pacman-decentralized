"""Plot a two-variable sweep as a crash-rate heatmap.

  python plot.py fov_x_offset

Reads results/<sweep>/trials.csv and meta.json, averages `crash` over the
trials in each cell, and writes results/<sweep>/heatmap.png.
"""

import argparse
import collections
import csv
import json
import os

import matplotlib
matplotlib.use("Agg")  # write files only, no window
import matplotlib.pyplot as plt
from matplotlib.colors import LinearSegmentedColormap

from run import RESULTS_DIR

# one hue, light (no crashes) -> dark (always crashes)
CRASH_CMAP = LinearSegmentedColormap.from_list(
    "crash", ["#cceffd", "#5ba0ea", "#3365ed", "#1b39be", "#190e7e"])

LABELS = {
  "fov_deg": "Horizontal FOV (deg)",
  "max_range": "Max range (cm)",
  "fps": "Frame rate (Hz)",
  "p_detect": "Per-frame detection probability",
  "reaction_time": "Reaction time (s)",
  "speed": "Robot speed (cm/s)",
  "arrival_offset": "Arrival offset (s)",
}


def main():
  parser = argparse.ArgumentParser(description="Plot a crash-rate heatmap")
  parser.add_argument("sweep")
  args = parser.parse_args()

  sweep_dir = os.path.join(RESULTS_DIR, args.sweep)
  with open(os.path.join(sweep_dir, "meta.json")) as f:
    meta = json.load(f)
  y_name, x_name = list(meta["swept"])  # first swept var on y, second on x
  xs, ys = meta["swept"][x_name], meta["swept"][y_name]

  crashes = collections.defaultdict(int)
  counts = collections.defaultdict(int)
  with open(os.path.join(sweep_dir, "trials.csv")) as f:
    for row in csv.DictReader(f):
      key = (float(row[y_name]), float(row[x_name]))
      crashes[key] += int(row["crash"])
      counts[key] += 1
  grid = [[crashes[(y, x)] / counts[(y, x)] for x in xs] for y in ys]

  fig, ax = plt.subplots(figsize=(14, 7))
  mesh = ax.pcolormesh(xs, ys, grid, cmap=CRASH_CMAP, vmin=0, vmax=1,
                       shading="nearest", edgecolors="white", linewidth=0.004)

  # one tick per configuration value
  ax.set_xticks(xs, [f"{x:g}" for x in xs], rotation=90, fontsize=8)
  ax.set_yticks(ys, [f"{y:g}" for y in ys], fontsize=8)

  # crash rate as a percentage inside each cell
  for i, y in enumerate(ys):
    for j, x in enumerate(xs):
      rate = grid[i][j]
      ax.text(x, y, f"{rate:.0%}", ha="center", va="center", fontsize=6,
              color="white" if rate > 0.5 else "#222222")
  bar = fig.colorbar(mesh, ax=ax)
  bar.set_label(f"Crash rate ({meta['reps']} trials per cell)")
  ax.set_xlabel(LABELS.get(x_name, x_name))
  ax.set_ylabel(LABELS.get(y_name, y_name))

  baseline = meta["baseline"]
  fixed = ", ".join(f"{k}={v:g}" for k, v in baseline.items()
                    if k not in meta["swept"] and k != "dt")
  ax.set_title(f"Crash rate: {LABELS.get(y_name, y_name)} vs "
               f"{LABELS.get(x_name, x_name)}\n{fixed}", fontsize=9)

  if y_name == "fov_deg":  # above 90 deg there's no geometric blind spot
    ax.axhline(90, color="#555555", linewidth=1, linestyle="--")
    ax.text(xs[-1], 91, "FOV = 90°", ha="right", va="bottom",
            fontsize=8, color="#333333")

  for side in ("top", "right"):
    ax.spines[side].set_visible(False)
  fig.tight_layout()
  out = os.path.join(sweep_dir, "heatmap.png")
  fig.savefig(out, dpi=150)
  print(f"wrote {out}")


if __name__ == "__main__":
  main()
