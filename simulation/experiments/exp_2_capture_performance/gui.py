"""Watch a single trial for sanity checks.

  python gui.py --placement 5 --rep 0
  python gui.py --policy camera --max-range 100 --playback 4
Space = pause, R = restart, N = next rep, P = next placement. Uses the same
Trial.step() as the experiment, so what you see is what gets measured.
"""

import argparse
import math
import tkinter as tk

from placements import NUM_PLACEMENTS
from trial import Trial, add_config_args, config_from_args

ONE_SECOND_IN_MS=1000
SCALE=4.0         # px per cm
MARGIN=60         # px around the maze
STATUS_HEIGHT=30


class GUI:
  def __init__(self, config, placement_id, rep, hz=60, playback=1.0):
    self.config = config
    self.placement_id = placement_id
    self.rep = rep
    self.interval_ms = round(ONE_SECOND_IN_MS / hz)
    # simulation steps per frame, so the trial plays at `playback` x real time
    self.steps_per_tick = max(1, round(playback / hz / config.dt))
    self.paused = False

    self.trial = Trial(config, placement_id, rep)
    self.width = self.trial.maze.width * SCALE + 2 * MARGIN
    self.height = self.trial.maze.height * SCALE + 2 * MARGIN

    self.root = tk.Tk()
    self.root.title("Exp 2: capture performance")
    self.canvas = tk.Canvas(self.root, width=self.width,
                            height=self.height + STATUS_HEIGHT, bg="gray",
                            highlightthickness=0)
    self.canvas.pack()
    self.root.bind("<KeyPress-space>", lambda e: self._toggle_pause())
    self.root.bind("<KeyPress-r>", lambda e: self._new_trial())
    self.root.bind("<KeyPress-n>", lambda e: self._new_trial(rep=self.rep + 1))
    self.root.bind("<KeyPress-p>", lambda e: self._new_trial(
        placement_id=(self.placement_id + 1) % NUM_PLACEMENTS, rep=0))
    self._new_trial()

  def _px(self, x, y):
    return MARGIN + x * SCALE, MARGIN + y * SCALE

  def _toggle_pause(self):
    self.paused = not self.paused

  def _new_trial(self, placement_id=None, rep=None):
    if placement_id is not None:
      self.placement_id = placement_id
    if rep is not None:
      self.rep = rep
    self.trial = Trial(self.config, self.placement_id, self.rep)
    maze = self.trial.maze

    self.canvas.delete("all")
    # the tape: a line for every road
    for start, moves in maze.moves.items():
      for end in moves.values():
        (x1, y1), (x2, y2) = (self._px(*maze.position(i)) for i in (start, end))
        self.canvas.create_line(x1, y1, x2, y2, width=6, fill="black")

    ghost, pacman = self.trial.ghost, self.trial.pacman
    self._cone = self.canvas.create_arc(0, 0, 0, 0, style=tk.PIESLICE,
                                        outline=ghost.color, dash=(4, 4))
    self._bodies = {robot: self.canvas.create_oval(0, 0, 0, 0,
                                                   fill=robot.color)
                    for robot in (pacman, ghost)}
    self._line = self.canvas.create_line(0, 0, 0, 0, width=3)
    self._status = self.canvas.create_text(8, self.height + STATUS_HEIGHT / 2,
                                           anchor="w", fill="white")

  def _draw(self):
    config, trial = self.config, self.trial
    r = config.diameter / 2 * SCALE
    for robot, body in self._bodies.items():
      px, py = self._px(*robot.pose()[:2])
      self.canvas.coords(body, px - r, py - r, px + r, py + r)

    # ghost orientation line and camera cone (red while Pacman is in view)
    x, y, orientation = trial.ghost.pose()
    px, py = self._px(x, y)
    self.canvas.coords(self._line, px, py, px + r * math.cos(orientation),
                       py + r * math.sin(orientation))
    max_range = config.max_range * SCALE
    self.canvas.coords(self._cone, px - max_range, py - max_range,
                       px + max_range, py + max_range)
    # tk arcs: degrees counterclockwise from +x; our y points down
    self.canvas.itemconfigure(
        self._cone, start=-math.degrees(orientation) - config.fov_deg / 2,
        extent=config.fov_deg,
        outline="red" if trial.ghost.camera.in_view(trial.pacman)
        else trial.ghost.color)

    if not trial.done:
      outcome = "searching"
    else:
      outcome = "CAPTURED" if trial.captured else "TIMED OUT"
    p = trial.placement
    text = (f"{config.policy}   placement {p.id} ({p.bin}, "
            f"{p.start_dist:.0f} cm)   rep {self.rep}   "
            f"time {trial.curr_time:.1f}s   {outcome}   "
            f"decisions {trial.ghost.decisions}  spins {trial.ghost.spins}   "
            f"[space] pause [r] restart [n] next rep [p] next placement")
    self.canvas.itemconfigure(self._status, text=text)

  def _tick(self):
    if not self.paused:
      for _ in range(self.steps_per_tick):
        self.trial.step()
    self._draw()
    self.root.after(self.interval_ms, self._tick)

  def run(self):
    self._tick()
    self.root.mainloop()


def main():
  parser = argparse.ArgumentParser(description="Watch one capture trial")
  add_config_args(parser)
  parser.add_argument("--placement", type=int, default=0,
                      help=f"placement id, 0..{NUM_PLACEMENTS - 1}")
  parser.add_argument("--rep", type=int, default=0)
  parser.add_argument("--playback", type=float, default=1.0,
                      help="speed multiplier (default %(default)s)")
  args = parser.parse_args()
  GUI(config_from_args(args), args.placement, args.rep,
      playback=args.playback).run()


if __name__ == "__main__":
  main()
