"""Watch a single trial for sanity checks.

  python gui.py --seed 3 --fov-deg 90 --arrival-offset 0
  python gui.py --from-csv results/fov_x_offset/trials.csv --row 1234
Space = pause, R = restart, N = next seed. Uses the same Trial.step() as
the experiment, so what you see is what gets measured.
"""

import argparse
import csv
import dataclasses
import itertools
import math
import tkinter as tk

from trial import Config, Trial, add_config_args, config_from_args

ONE_SECOND_IN_MS=1000
CANVAS_PX=700
STATUS_HEIGHT=30


class GUI:
  def __init__(self, config, seed, hz=60, playback=1.0):
    self.config = config
    self.seed = seed
    self.interval_ms = round(ONE_SECOND_IN_MS / hz)
    # simulation steps per frame, so the trial plays at `playback` x real time
    self.steps_per_tick = max(1, round(playback / hz / config.dt))
    self.paused = False

    # fit both starting positions (plus a margin) in the window
    extent = (config.start_dist + config.speed * config.arrival_offset
              + config.diameter * 2)
    self.scale = CANVAS_PX / (2 * extent)  # px per cm
    self.center = CANVAS_PX / 2

    self.root = tk.Tk()
    self.root.title("Exp 1: collision avoidance")
    self.canvas = tk.Canvas(self.root, width=CANVAS_PX,
                            height=CANVAS_PX + STATUS_HEIGHT, bg="gray",
                            highlightthickness=0)
    self.canvas.pack()
    self.root.bind("<KeyPress-space>", lambda e: self._toggle_pause())
    self.root.bind("<KeyPress-r>", lambda e: self._new_trial(self.seed))
    self.root.bind("<KeyPress-n>", lambda e: self._new_trial(self.seed + 1))
    self._new_trial(seed)

  def _px(self, x, y):
    return self.center + x * self.scale, self.center + y * self.scale

  def _toggle_pause(self):
    self.paused = not self.paused

  def _new_trial(self, seed):
    self.seed = seed
    self.trial = Trial(self.config, seed)
    self.canvas.delete("all")
    # the two paths
    self.canvas.create_line(0, self.center, CANVAS_PX, self.center,
                            width=4, fill="black")
    self.canvas.create_line(self.center, 0, self.center, CANVAS_PX,
                            width=4, fill="black")
    self._items = {}
    for robot in self.trial.robots:
      cone = self.canvas.create_arc(0, 0, 0, 0, style=tk.PIESLICE,
                                    outline=robot.color, dash=(4, 4))
      body = self.canvas.create_oval(0, 0, 0, 0, fill=robot.color)
      line = self.canvas.create_line(0, 0, 0, 0, width=3)
      self._items[robot] = (cone, body, line)
    self._status = self.canvas.create_text(8, CANVAS_PX + STATUS_HEIGHT / 2,
                                           anchor="w", fill="white")

  def _draw(self):
    config = self.config
    r = config.diameter / 2 * self.scale
    max_range = config.max_range * self.scale  # camera range, in px
    for robot, (cone, body, line) in self._items.items():
      x, y, orientation = robot.pose()
      px, py = self._px(x, y)
      # tk arcs: degrees counterclockwise from +x; our y points down
      self.canvas.coords(cone, px - max_range, py - max_range,
                         px + max_range, py + max_range)
      self.canvas.itemconfigure(
          cone, start=-math.degrees(orientation) - config.fov_deg / 2,
          extent=config.fov_deg,
          outline="red" if robot.detect_time is not None else robot.color)
      self.canvas.coords(body, px - r, py - r, px + r, py + r)
      self.canvas.itemconfigure(body, width=3 if robot.stopped else 1)
      self.canvas.coords(line, px, py, px + r * math.cos(orientation),
                         py + r * math.sin(orientation))

    trial = self.trial
    if not trial.done:
      outcome = "running"
    else:
      outcome = "CRASH" if trial.crashed else "no crash"
    detect = ("-" if trial.first_detect_sep is None
              else f"{trial.first_detect_sep:.1f} cm")
    text = (f"seed {self.seed}   time {trial.curr_time:.2f}s   {outcome}   "
            f"min sep {trial.min_sep:.1f} cm   first detect {detect}   "
            f"[space] pause  [r] restart  [n] next seed")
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
  parser = argparse.ArgumentParser(description="Watch one collision trial")
  add_config_args(parser)
  parser.add_argument("--seed", type=int, default=0)
  parser.add_argument("--playback", type=float, default=1.0,
                      help="speed multiplier (default %(default)s)")
  parser.add_argument("--from-csv", metavar="TRIALS_CSV",
                      help="replay a trial from a results trials.csv "
                           "(overrides the config flags and --seed)")
  parser.add_argument("--row", type=int, default=0,
                      help="data row of --from-csv to replay, 0-based")
  args = parser.parse_args()

  if args.from_csv:
    with open(args.from_csv) as f:
      row = next(itertools.islice(csv.DictReader(f), args.row, None))
    config = Config(**{field.name: float(row[field.name])
                       for field in dataclasses.fields(Config)})
    seed = int(row["seed"])
  else:
    config, seed = config_from_args(args), args.seed
  GUI(config, seed, playback=args.playback).run()


if __name__ == "__main__":
  main()
