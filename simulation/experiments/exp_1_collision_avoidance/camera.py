import math


class Camera:
  """Forward-facing camera mounted on `owner`. Units: cm, s, radians.

  Captures a frame every 1/fps seconds. In each frame, another robot is
  detected (independently, with probability p_detect) if it is within
  +-fov/2 of the owner's orientation and no farther than max_range.
  """

  def __init__(self, owner, others, fov_deg, max_range, fps, p_detect, rng):
    assert owner not in others
    self.owner = owner
    self.others = others
    self.half_fov = math.radians(fov_deg) / 2
    self.max_range = max_range
    self.period = 1.0 / fps
    self.p_detect = p_detect
    self.rng = rng
    # random frame phase, so the first capture isn't always at time 0
    self._next_frame = rng.uniform(0.0, self.period)

  def in_view(self, other):
    """Whether `other` is inside the FOV cone and range (ignores p_detect)."""
    x, y, orientation = self.owner.pose()
    ox, oy, _ = other.pose()
    if math.hypot(ox - x, oy - y) > self.max_range:
      return False
    bearing = math.atan2(oy - y, ox - x) - orientation
    bearing = math.atan2(math.sin(bearing), math.cos(bearing))  # wrap
    return abs(bearing) <= self.half_fov

  def capture(self, curr_time):
    """If a frame is due at curr_time, capture it and return the list of
    detected robot ids (possibly empty). Return None if no frame is due."""
    if curr_time < self._next_frame:
      return None
    while self._next_frame <= curr_time:
      self._next_frame += self.period
    return [other.id for other in self.others
            if self.in_view(other) and self.rng.random() < self.p_detect]
