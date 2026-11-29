"""Ghost policies: which way to go at an intersection.

A policy has two methods, both called by the Ghost:
  observe(ghost, detections)  every camera frame (while driving or rotating).
                              detections = {robot_id: (distance, bearing)},
                              empty if nothing was seen.
  choose(ghost, exits)        at an intersection with 2+ exits. `exits` is a
                              set of directions (0/90/180/270 deg), never
                              including the way back. Return Go(direction)
                              or Spin(); after a Spin, choose() is called
                              again at the same intersection.

Intersections with only one exit are taken without asking the policy.
"""

import collections

Go = collections.namedtuple("Go", ["direction"])
Spin = collections.namedtuple("Spin", [])  # rotate 360 deg in place


class RandomPolicy:
  """Baseline: a uniformly random exit."""

  def __init__(self, rng):
    self.rng = rng

  def observe(self, ghost, detections):
    pass

  def choose(self, ghost, exits):
    return Go(self.rng.choice(sorted(exits)))


class CameraPolicy:
  """Simple Camera Policy (see EXPERIMENT.md). TODO."""

  def __init__(self, rng):
    self.rng = rng

  def observe(self, ghost, detections):
    raise NotImplementedError("CameraPolicy.observe: TODO")

  def choose(self, ghost, exits):
    raise NotImplementedError("CameraPolicy.choose: TODO")
