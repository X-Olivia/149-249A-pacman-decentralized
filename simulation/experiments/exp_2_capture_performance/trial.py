"""One trial: one ghost searches the maze for a stationary Pacman.

A trial is (config, placement_id, rep). The seed depends only on
(placement_id, rep), so every policy and camera spec gets the same random
draws for the same placement and repetition. Units: cm, s.
"""

import dataclasses
import math
import random

from maze import Maze
from placements import make_placements
from policy import CameraPolicy, RandomPolicy
from robot import Ghost, Pacman

POLICIES = {"random": RandomPolicy, "camera": CameraPolicy}


@dataclasses.dataclass(frozen=True)
class Config:
  policy: str = "random"            # "random" or "camera"
  # camera
  fov_deg: float = 55.0             # horizontal FOV
  max_range: float = 50.0           # cm
  fps: float = 10.0                 # Hz
  p_detect: float = 0.9             # per-frame detection probability
  # controls
  speed: float = 30.0               # cm/s
  rotation_speed_deg: float = 90.0  # deg/s, turning and spinning in place
  diameter: float = 10.0            # cm, captured if centers are closer
  timeout: float = 600.0            # s
  dt: float = 0.01                  # s, simulation time step


def trial_seed(placement_id, rep):
  return placement_id * 1000 + rep


class Trial:
  def __init__(self, config, placement_id, rep):
    self.config = config
    self.maze = Maze()
    self.placement = make_placements(self.maze)[placement_id]
    self.rep = rep
    self.seed = trial_seed(placement_id, rep)
    rng = random.Random(self.seed)
    # draw sub-seeds in a fixed order, so every policy gets the same streams
    camera_rng = random.Random(rng.getrandbits(64))
    policy_rng = random.Random(rng.getrandbits(64))

    p = self.placement
    self.pacman = Pacman(*self.maze.position(p.pacman))
    self.ghost = Ghost(self.maze, p.ghost, math.radians(p.ghost_direction),
                       POLICIES[config.policy](policy_rng), config.speed,
                       config.rotation_speed_deg)
    self.ghost.register_camera([self.pacman], config.fov_deg,
                               config.max_range, config.fps, config.p_detect,
                               camera_rng)
    self.robots = [self.pacman, self.ghost]

    self.steps = 0
    self.captured = False
    self.done = False

  @property
  def curr_time(self):
    return self.steps * self.config.dt

  def separation(self):
    (gx, gy, _), (px, py, _) = self.ghost.pose(), self.pacman.pose()
    return math.hypot(gx - px, gy - py)

  def step(self):
    if self.done:
      return
    self.ghost.step(self.curr_time, self.config.dt)
    self.steps += 1
    if self.separation() < self.config.diameter:
      self.captured = True
      self.done = True
    elif self.curr_time >= self.config.timeout:
      self.done = True

  def run(self):
    while not self.done:
      self.step()
    return self.result()

  def result(self):
    p = self.placement
    return {
        "placement_id": p.id,
        "rep": self.rep,
        "seed": self.seed,
        "bin": p.bin,
        "start_dist": round(p.start_dist, 3),
        **dataclasses.asdict(self.config),
        "captured": int(self.captured),
        "capture_time": round(self.curr_time, 3),  # = timeout if not captured
        "decisions": self.ghost.decisions,
        "spins": self.ghost.spins,
    }


def add_config_args(parser):
  """Add one --flag per Config field (e.g. --max-range), defaulting to baseline."""
  for field in dataclasses.fields(Config):
    extra = {"choices": sorted(POLICIES)} if field.name == "policy" else {}
    parser.add_argument("--" + field.name.replace("_", "-"),
                        type=type(field.default), default=field.default,
                        help=f"default {field.default}", **extra)


def config_from_args(args):
  return Config(**{f.name: getattr(args, f.name)
                   for f in dataclasses.fields(Config)})
