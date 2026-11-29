"""Run every configuration on every placement and save every trial.

  python run.py

Writes results/trials.csv (one row per trial) and results/meta.json (how
the run was done). Repetition r of placement p uses the same seed under
every configuration, so differences come from the policy / camera range.
"""

import argparse
import csv
import dataclasses
import datetime
import json
import multiprocessing
import os
import subprocess
import time

from placements import NUM_PLACEMENTS
from trial import Config, Trial

MAX_RANGES = [25.0, 50.0, 75.0, 100.0, 150.0]  # cm

# The random policy ignores the camera, so it only runs once (at the
# baseline max_range, which it doesn't use).
CONFIGS = [Config(policy="random")] + [
    Config(policy="camera", max_range=r) for r in MAX_RANGES]

RESULTS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           "results")


def run_one(job):
  config, placement_id, rep = job
  return Trial(config, placement_id, rep).run()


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
  parser = argparse.ArgumentParser(description="Run the capture experiment")
  parser.add_argument("--reps", type=int, default=100,
                      help="repetitions per placement (default %(default)s)")
  parser.add_argument("--workers", type=int, default=os.cpu_count(),
                      help="parallel processes (default %(default)s)")
  args = parser.parse_args()

  jobs = [(config, placement_id, rep)
          for config in CONFIGS
          for placement_id in range(NUM_PLACEMENTS)
          for rep in range(args.reps)]
  os.makedirs(RESULTS_DIR, exist_ok=True)
  print(f"{len(CONFIGS)} configs x {NUM_PLACEMENTS} placements x "
        f"{args.reps} reps = {len(jobs)} trials on {args.workers} workers")

  start = time.monotonic()
  with open(os.path.join(RESULTS_DIR, "trials.csv"), "w", newline="") as f, \
       multiprocessing.Pool(args.workers) as pool:
    writer = None
    for i, row in enumerate(pool.imap(run_one, jobs, chunksize=50), 1):
      if writer is None:
        writer = csv.DictWriter(f, fieldnames=list(row))
        writer.writeheader()
      writer.writerow(row)
      if i % 5000 == 0 or i == len(jobs):
        print(f"  {i}/{len(jobs)} trials ({time.monotonic() - start:.0f}s)")
  elapsed = time.monotonic() - start

  meta = {
    "configs": [dataclasses.asdict(c) for c in CONFIGS],
    "max_ranges": MAX_RANGES,
    "placements": NUM_PLACEMENTS,
    "reps": args.reps,
    "seeds": "placement_id * 1000 + rep, shared by every config",
    "trials": len(jobs),
    "date": datetime.datetime.now().isoformat(timespec="seconds"),
    "git_commit": git_commit(),
    "runtime_s": round(elapsed, 1),
  }
  with open(os.path.join(RESULTS_DIR, "meta.json"), "w") as f:
    json.dump(meta, f, indent=2)
  print(f"done in {elapsed:.0f}s -> {RESULTS_DIR}")


if __name__ == "__main__":
  main()
