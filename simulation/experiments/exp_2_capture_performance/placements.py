"""The fixed set of starting placements, split evenly across distance bins.

A placement is where the ghost starts (intersection + direction it faces)
and where Pacman sits. The same seed always gives the same placements, so
every policy and camera spec is tested on identical placements.
"""

import collections
import math
import random

NUM_PLACEMENTS = 100
PLACEMENT_SEED = 0

# straight-line ghost-to-Pacman distance bins in cm: (name, low, high)
BINS = [("close", 0, 60), ("moderate", 60, 120), ("far", 120, math.inf)]

Placement = collections.namedtuple(
    "Placement", ["id", "bin", "ghost", "ghost_direction", "pacman",
                  "start_dist"])


def distance(maze, a, b):
  (ax, ay), (bx, by) = maze.position(a), maze.position(b)
  return math.hypot(ax - bx, ay - by)


def bin_of(dist):
  for name, low, high in BINS:
    if low <= dist < high:
      return name


def make_placements(maze, n=NUM_PLACEMENTS, seed=PLACEMENT_SEED):
  rng = random.Random(seed)
  intersections = sorted(maze.intersections)

  # every (ghost, pacman) pair of different intersections, grouped by bin
  pairs = {name: [] for name, _, _ in BINS}
  for ghost in intersections:
    for pacman in intersections:
      if ghost != pacman:
        pairs[bin_of(distance(maze, ghost, pacman))].append((ghost, pacman))

  placements = []
  for b, (name, _, _) in enumerate(BINS):
    count = n // len(BINS) + (1 if b < n % len(BINS) else 0)  # 34, 33, 33
    # without replacement, so no two placements share a pair
    for ghost, pacman in rng.sample(pairs[name], count):
      direction = rng.choice(sorted(maze.moves[ghost]))
      placements.append(Placement(len(placements), name, ghost, direction,
                                  pacman, distance(maze, ghost, pacman)))
  return placements
