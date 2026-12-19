"""One trial: two robots approach a perpendicular crossing at (0, 0).

Robot A drives along the x-axis (facing +x), robot B along the y-axis
(facing +y, i.e. down on screen). A arrives first; B starts farther back by
speed * arrival_offset. Units: cm, s.
"""

import dataclasses
import math
import random

from robot import Robot


@dataclasses.dataclass(frozen=True)
class Config:
  # independent variables (defaults = baseline)
  fov_deg: float = 55.0         # horizontal FOV
  max_range: float = 50.0       # cm
  fps: float = 10.0             # Hz
  p_detect: float = 0.9         # per-frame detection probability
  reaction_time: float = 0.1    # s, from detection to stopping
  speed: float = 30.0           # cm/s, same for both robots
  arrival_offset: float = 0.5   # s, how much later B would arrive than A
  # controls
  diameter: float = 10.0        # cm, crash if centers are closer than this
  start_dist: float = 150.0     # cm, A's starting distance to the intersection
  dt: float = 0.001             # s, simulation time step


class Trial:
  def __init__(self, config, seed):
    self.config = config
    self.seed = seed
    rng = random.Random(seed)

    b_start = config.start_dist + config.speed * config.arrival_offset
    self.a = Robot("A", -config.start_dist, 0.0, 0.0, config.speed,
                   config.reaction_time, color="orange")
    self.b = Robot("B", 0.0, -b_start, math.pi / 2, config.speed,
                   config.reaction_time, color="cyan")
    self.robots = [self.a, self.b]
    for robot, other in ((self.a, self.b), (self.b, self.a)):
      robot.register_camera([other], config.fov_deg, config.max_range,
                            config.fps, config.p_detect,
                            random.Random(rng.getrandbits(64)))

    self.steps = 0
    self.crashed = False
    self.done = False
    self.min_sep = self.separation()
    self.first_detect_sep = None  # separation when either robot first detects
    # safety cap: B clears the intersection by then even if nobody stops
    self.max_time = ((b_start + config.diameter) / config.speed
                     + config.reaction_time + 1.0)

  @property
  def curr_time(self):
    return self.steps * self.config.dt

  def separation(self):
    (ax, ay, _), (bx, by, _) = self.a.pose(), self.b.pose()
    return math.hypot(ax - bx, ay - by)

  def step(self):
    if self.done:
      return
    curr_time, dt = self.curr_time, self.config.dt
    # sense everything first, then move, so neither robot gets to go first
    for robot in self.robots:
      robot.sense(curr_time)
    if (self.first_detect_sep is None
        and any(r.detect_time is not None for r in self.robots)):
      self.first_detect_sep = self.separation()
    for robot in self.robots:
      robot.move(curr_time, dt)
    self.steps += 1

    sep = self.separation()
    self.min_sep = min(self.min_sep, sep)
    if sep < self.config.diameter:
      self.crashed = True
      self.done = True
    elif self._safe() or self.curr_time >= self.max_time:
      self.done = True

  def _safe(self):
    """No crash can happen anymore: every robot is stopped or has cleared
    the intersection by more than one diameter."""
    return all(r.stopped or r.progress() > self.config.diameter
               for r in self.robots)

  def run(self):
    while not self.done:
      self.step()
    return self.result()

  def result(self):
    return {
        "seed": self.seed,
        **dataclasses.asdict(self.config),
        "crash": int(self.crashed),
        "min_sep": round(self.min_sep, 3),
        "first_detect_sep": (None if self.first_detect_sep is None
                             else round(self.first_detect_sep, 3)),
        "a_detected_b": int(self.a.detect_time is not None),
        "b_detected_a": int(self.b.detect_time is not None),
        "end_time": round(self.curr_time, 3),
    }


def add_config_args(parser):
  """Add one --flag per Config field (e.g. --fov-deg), defaulting to baseline."""
  for field in dataclasses.fields(Config):
    parser.add_argument("--" + field.name.replace("_", "-"), type=float,
                        default=field.default, help=f"default {field.default}")


def config_from_args(args):
  return Config(**{f.name: getattr(args, f.name)
                   for f in dataclasses.fields(Config)})
