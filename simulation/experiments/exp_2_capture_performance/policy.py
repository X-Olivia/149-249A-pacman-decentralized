"""Ghost policies: which way to go at an intersection.

A policy has two methods, both called by the Ghost:
  observe(ghost, detections)  every camera frame that detected something
                              (while driving or rotating). detections =
                              {robot_id: (distance, bearing)}, never empty.
  choose(ghost, exits)        at an intersection with 2+ exits. `exits` is a
                              set of directions (0/90/180/270 deg), never
                              including the way back. Return Go(direction)
                              or Spin(); after a Spin, choose() is called
                              again at the same intersection.

Intersections with only one exit are taken without asking the policy.
"""

import collections, math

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

  # (ghost_orientation, distance_to_pacman, angle_to_pacman)
  _latest_pacman_sighting: tuple[float, float, float] | None

  def __init__(self, rng):
    self.rng = rng
    self._did_spin = False
    self._latest_pacman_sighting = None

  def _reset_vars(self):
    self._did_spin = False
    self._latest_pacman_sighting = None

  def _get_best_dir_to_pacman(self, exits):
    assert self._latest_pacman_sighting is not None
    ori_ghost_at_sighting, _, rads_pac = self._latest_pacman_sighting
    absolute_angle_pac = math.degrees(ori_ghost_at_sighting + rads_pac) % 360

    best_angle_diff = float('inf')
    best_dir = None
    for direction in exits:
      # wrap to [-180, 180) so e.g. 350 and 0 are 10 degrees apart, not 350
      angle_to_dir = abs((absolute_angle_pac - direction + 180) % 360 - 180)
      if angle_to_dir < best_angle_diff:
        best_angle_diff = angle_to_dir
        best_dir = direction
    assert best_dir is not None
    return best_dir

  def observe(self, ghost, detections):
    sighting = detections.get("pacman")
    if sighting is None:  # only something else was seen
      return
    dist_pac, angle_pac = sighting
    _, _, ori_ghost = ghost.pose()
    self._latest_pacman_sighting = (ori_ghost, dist_pac, angle_pac)

  def choose(self, ghost, exits):
    if self._latest_pacman_sighting is not None:
      best_dir = self._get_best_dir_to_pacman(exits)
      self._reset_vars()
      return Go(best_dir)
    elif not self._did_spin:
      self._did_spin = True
      return Spin()
    else:
      self._reset_vars()
      return Go(self.rng.choice(sorted(exits)))
