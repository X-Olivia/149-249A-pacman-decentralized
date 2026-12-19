import math

from camera import Camera
from policy import Go, Spin


def direction_of(orientation):
  """Snap an orientation in radians to the nearest of 0/90/180/270 degrees."""
  return round(math.degrees(orientation) / 90) % 4 * 90


class Pacman:
  """Stationary target sitting on an intersection."""

  def __init__(self, x, y, id="pacman", color="dark red"):
    self.id = id
    self.color = color
    self._x, self._y = x, y

  def pose(self):
    return self._x, self._y, 0.0


class Ghost:
  """Drives between intersections; its policy picks where to go next.

  `orientation` is the direction the ghost faces, in radians (0 = right,
  pi/2 = down on screen). Turning takes time (rotation_speed_deg per second)
  and the camera keeps capturing while turning. Ghosts never turn back,
  except at a dead end.
  """

  def __init__(self, maze, intersection, orientation, policy, speed,
               rotation_speed_deg, id="ghost", color="orange"):
    self.id = id
    self.color = color
    self.maze = maze
    self.policy = policy
    self.speed = speed
    self.rotation_speed = math.radians(rotation_speed_deg)
    self._x, self._y = maze.position(intersection)
    self._orientation = orientation

    self._camera = None         # attached with register_camera()
    self._here = intersection   # intersection we're on, None while driving
    self._target = None         # intersection we're driving to
    self._turn_left = 0.0       # radians still to rotate (signed)

    # stats
    self.decisions = 0          # times the policy was asked to choose
    self.spins = 0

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

  @property
  def orientation(self):
    return self._orientation

  def exits(self):
    """Directions out of the current intersection, minus the way back
    (unless it's a dead end)."""
    roads = set(self.maze.moves[self._here])
    back = (direction_of(self._orientation) + 180) % 360
    return (roads - {back}) or roads

  # --- behavior ---------------------------------------------------------

  def step(self, curr_time, dt):
    detections = self._camera.capture(curr_time)
    if detections is not None and len(detections) > 0:
      self.policy.observe(self, detections)

    if self._turn_left:
      self._rotate(dt)
    elif self._target is None:
      self._decide()  # takes no time; turning starts next step
    else:
      self._drive(dt)

  def _decide(self):
    exits = self.exits()
    if len(exits) == 1:
      action = Go(next(iter(exits)))
    else:
      action = self.policy.choose(self, exits)
      self.decisions += 1

    if isinstance(action, Spin):
      self.spins += 1
      self._turn_left = 2 * math.pi  # then decide again
    elif isinstance(action, Go) and action.direction in exits:
      turn = (action.direction - direction_of(self._orientation) + 180) % 360 - 180
      self._turn_left = math.radians(turn)
      self._target = self.maze.moves[self._here][action.direction]
    else:
      raise ValueError(f"policy returned {action!r}; exits are {exits}")

  def _rotate(self, dt):
    amount = math.copysign(min(abs(self._turn_left), self.rotation_speed * dt),
                           self._turn_left)
    self._orientation += amount
    self._turn_left -= amount
    if abs(self._turn_left) < 1e-9:
      self._turn_left = 0.0
      # snap to the exact maze direction so errors don't build up
      self._orientation = math.radians(direction_of(self._orientation))

  def _forward(self, d):
    self._x += d * math.cos(self._orientation)
    self._y += d * math.sin(self._orientation)

  def _drive(self, dt):
    tx, ty = self.maze.position(self._target)
    remaining = math.hypot(tx - self._x, ty - self._y)
    d = self.speed * dt
    self._here = None
    if d >= remaining:
      # arrive exactly on the intersection
      self._x, self._y = tx, ty
      self._here, self._target = self._target, None
    else:
      self._forward(d)
