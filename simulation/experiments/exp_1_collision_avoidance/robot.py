import math

from camera import Camera


class Robot:
  """A robot driving in a straight line at constant speed. Units: cm, s.

  `orientation` is the direction the robot faces (and drives), in radians:
  0 = +x (right), pi/2 = +y (down on screen).

  Policy: once its camera detects another robot, it stops reaction_time
  seconds later (and stays stopped). Stopping is instant (no braking).
  """

  def __init__(self, id, x, y, orientation, speed, reaction_time,
               color="orange"):
    self.id = id
    self.color = color
    self.speed = speed
    self.reaction_time = reaction_time
    self._x, self._y, self._orientation = x, y, orientation

    self._camera = None       # attached with register_camera()
    self.detect_time = None   # when the camera first detected another robot
    self.stopped = False

  # --- sensors ----------------------------------------------------------

  def register_camera(self, others, fov_deg, max_range, fps, p_detect, rng):
    assert self not in others
    self._camera = Camera(self, others, fov_deg, max_range, fps, p_detect, rng)

  @property
  def camera(self):
    return self._camera

  # --- pose -------------------------------------------------------------

  def pose(self):
    return self._x, self._y, self._orientation

  def progress(self):
    """Signed distance traveled past the intersection at (0, 0) along the
    robot's path (negative while still approaching)."""
    return (self._x * math.cos(self._orientation)
            + self._y * math.sin(self._orientation))

  # --- behavior ---------------------------------------------------------

  def sense(self, curr_time):
    if self.detect_time is not None:
      return
    detected = self._camera.capture(curr_time)
    if detected:
      self.detect_time = curr_time

  def move(self, curr_time, dt):
    if self.stopped:
      return
    if (self.detect_time is not None
        and curr_time >= self.detect_time + self.reaction_time):
      self.stopped = True
      return
    self._x += self.speed * dt * math.cos(self._orientation)
    self._y += self.speed * dt * math.sin(self._orientation)
