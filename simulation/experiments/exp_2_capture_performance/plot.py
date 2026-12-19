"""Plot capture times from results/trials.csv.

  python plot.py

Bars are the median capture time; whiskers span the 5th to 95th
percentile. Timed-out trials count as the timeout.
  results/policy_by_distance.png  random vs camera (50 cm range), per bin
  results/range_by_distance.png   one panel per bin, random vs camera at
                                  each max range
"""

import collections
import csv
import os
import statistics

import matplotlib
matplotlib.use("Agg")  # write files only, no window
import matplotlib.pyplot as plt

from placements import BINS
from run import MAX_RANGES, RESULTS_DIR

BASELINE_RANGE = 50.0
COLORS = {"random": "#257de0", "camera": "#f47230"}
LABELS = {"random": "Random policy", "camera": "Simple camera policy"}
BIN_NAMES = [name for name, _, _ in BINS]
BIN_LABELS = {"close": "Close (< 60 cm)", "moderate": "Moderate (60–120 cm)",
              "far": "Far (> 120 cm)"}


def stats(times):
  """(median, 5th percentile, 95th percentile)."""
  q = statistics.quantiles(times, n=20, method="inclusive")
  return statistics.median(times), q[0], q[18]


def bars(ax, x, times_list, policy, width):
  """Median bars with 5th-95th percentile whiskers."""
  medians, lows, highs = zip(*(stats(t) for t in times_list))
  ax.bar(x, medians, width, color=COLORS[policy], label=LABELS[policy],
         yerr=[[m - lo for m, lo in zip(medians, lows)],
               [hi - m for m, hi in zip(medians, highs)]],
         error_kw={"elinewidth": 1, "capsize": 3, "ecolor": "#333333"})


def style(ax):
  for side in ("top", "right"):
    ax.spines[side].set_visible(False)
  ax.grid(axis="y", color="#dddddd", linewidth=0.8)
  ax.set_axisbelow(True)


def main():
  # capture times grouped by (policy, max_range or None for random, bin)
  times = collections.defaultdict(list)
  with open(os.path.join(RESULTS_DIR, "trials.csv")) as f:
    for row in csv.DictReader(f):
      max_range = (None if row["policy"] == "random"
                   else float(row["max_range"]))
      times[(row["policy"], max_range, row["bin"])].append(
          float(row["capture_time"]))
  width = 0.38

  # 1. random vs camera at the baseline range, one pair of bars per bin
  fig, ax = plt.subplots(figsize=(8, 5))
  x = range(len(BIN_NAMES))
  bars(ax, [i - width / 2 for i in x],
       [times[("random", None, b)] for b in BIN_NAMES], "random", width)
  bars(ax, [i + width / 2 for i in x],
       [times[("camera", BASELINE_RANGE, b)] for b in BIN_NAMES],
       "camera", width)
  ax.set_xticks(list(x), [BIN_LABELS[b] for b in BIN_NAMES])
  ax.set_xlabel("Starting distance (straight line)")
  ax.set_ylabel("Capture time (s)")
  ax.set_title(f"Capture time by starting distance "
               f"(camera max range {BASELINE_RANGE:g} cm)")
  ax.legend(frameon=False)
  style(ax)
  fig.tight_layout()
  out = os.path.join(RESULTS_DIR, "policy_by_distance.png")
  fig.savefig(out, dpi=150)
  print(f"wrote {out}")

  # 2. one panel per bin: random vs camera at each max range
  fig, axes = plt.subplots(1, len(BIN_NAMES), figsize=(14, 5), sharey=True)
  x = range(len(MAX_RANGES))
  for ax, b in zip(axes, BIN_NAMES):
    bars(ax, [i - width / 2 for i in x],
         [times[("random", None, b)] for _ in MAX_RANGES], "random", width)
    bars(ax, [i + width / 2 for i in x],
         [times[("camera", r, b)] for r in MAX_RANGES], "camera", width)
    ax.set_xticks(list(x), [f"{r:g}" for r in MAX_RANGES])
    ax.set_xlabel("Camera max range (cm)")
    ax.set_title(BIN_LABELS[b])
    style(ax)
  axes[0].set_ylabel("Capture time (s)")
  axes[0].legend(frameon=False)
  fig.suptitle("Capture time by camera range")
  fig.tight_layout()
  out = os.path.join(RESULTS_DIR, "range_by_distance.png")
  fig.savefig(out, dpi=150)
  print(f"wrote {out}")


if __name__ == "__main__":
  main()
