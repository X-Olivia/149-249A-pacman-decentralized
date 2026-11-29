"""Run a parameter sweep and save every trial.

  python run.py fov_x_offset

Writes results/<sweep>/trials.csv (one row per trial) and meta.json (how
the sweep was run). Every configuration uses seeds 0..reps-1, so all cells
share the same random draws and every row can be replayed with gui.py.
"""

import argparse
import csv
import dataclasses
import datetime
import itertools
import json
import multiprocessing
import os
import subprocess
import time

from trial import Config, Trial


def frange(start, stop, step):
  """Inclusive float range, rounded to avoid 0.15000000000000002."""
  n = round((stop - start) / step)
  return [round(start + i * step, 6) for i in range(n + 1)]


# Each sweep varies some Config fields, and all others stay at the baseline.
SWEEPS = {
  "fov_x_offset": {
    "fov_deg": frange(40, 120, 5),            # 17 values
    "arrival_offset": frange(0, 0.5, 0.05),     # 11 values
  },
  "range_x_reaction_low_fov": {
    "max_range": frange(10, 100, 10),         # 10 values
    "reaction_time": frange(0, 0.5, 0.05),    # 11 values
  },
  "range_x_reaction_high_fov": {
    "max_range": frange(10, 100, 10),         # 10 values
    "reaction_time": frange(0, 0.5, 0.05),    # 11 values
  },
}

# Per-sweep overrides of the baseline for fields that aren't swept.
FIXED = {
  "range_x_reaction_low_fov": {"fov_deg": 55.0, "arrival_offset": 0.3},
  "range_x_reaction_high_fov": {"fov_deg": 100.0, "arrival_offset": 0.3},
}

RESULTS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           "results")


def run_one(job):
  config, seed = job
  return Trial(config, seed).run()


def git_commit():
  try:
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True,
                                     stderr=subprocess.DEVNULL).strip()
    dirty = subprocess.check_output(["git", "status", "--porcelain"],
                                    text=True).strip() != ""
    return commit + ("-dirty" if dirty else "")
  except (OSError, subprocess.CalledProcessError):
    return None


def main():
  parser = argparse.ArgumentParser(description="Run a parameter sweep")
  parser.add_argument("sweep", choices=sorted(SWEEPS))
  parser.add_argument("--reps", type=int, default=100,
                      help="trials per configuration (default %(default)s)")
  parser.add_argument("--workers", type=int, default=os.cpu_count(),
                      help="parallel processes (default %(default)s)")
  args = parser.parse_args()

  sweep = SWEEPS[args.sweep]
  fixed = FIXED.get(args.sweep, {})
  base = dataclasses.replace(Config(), **fixed)
  names = list(sweep)
  configs = [dataclasses.replace(base, **dict(zip(names, values)))
             for values in itertools.product(*sweep.values())]
  jobs = [(config, seed) for config in configs for seed in range(args.reps)]

  out_dir = os.path.join(RESULTS_DIR, args.sweep)
  os.makedirs(out_dir, exist_ok=True)
  print(f"{args.sweep}: {len(configs)} configs x {args.reps} reps = "
        f"{len(jobs)} trials on {args.workers} workers")

  start = time.monotonic()
  with open(os.path.join(out_dir, "trials.csv"), "w", newline="") as f, \
       multiprocessing.Pool(args.workers) as pool:
    writer = None
    for i, row in enumerate(pool.imap(run_one, jobs, chunksize=100), 1):
      if writer is None:
        writer = csv.DictWriter(f, fieldnames=list(row))
        writer.writeheader()
      writer.writerow(row)
      if i % 5000 == 0 or i == len(jobs):
        print(f"  {i}/{len(jobs)} trials ({time.monotonic() - start:.0f}s)")
  elapsed = time.monotonic() - start

  meta = {
    "sweep": args.sweep,
    "swept": sweep,
    "fixed": fixed,  # overrides of the default baseline for this sweep
    "baseline": dataclasses.asdict(base),  # values of every non-swept field
    "reps": args.reps,
    "seeds": f"0..{args.reps - 1} for every configuration",
    "trials": len(jobs),
    "date": datetime.datetime.now().isoformat(timespec="seconds"),
    "git_commit": git_commit(),
    "runtime_s": round(elapsed, 1),
  }
  with open(os.path.join(out_dir, "meta.json"), "w") as f:
    json.dump(meta, f, indent=2)
  print(f"done in {elapsed:.0f}s -> {out_dir}")


if __name__ == "__main__":
  main()
